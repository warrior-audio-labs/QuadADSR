#include "plugin.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <limits>

// Quad ADSR (Warrior Audio Labs): four independent ADSR envelopes, every
// stage of every envelope CV-controllable (own CV jack + attenuverter),
// exponential one-pole segments (coeff 1-exp(-4/(T*sr)); a segment
// completes after its spoken time or on reaching its target, then snaps
// to the target), retrigger-from-current, per-envelope Loop switch.
// Param/input/output enum order = panel creation (tab) order.

static float qaSan(float v) { return std::isfinite(v) ? v : 0.f; }
static float qaClamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static float qaTimeFrac(float sec) {
	return qaClamp01(std::log(std::max(sec, 0.001f) / 0.001f) / std::log(10000.f));
}
static float qaFracTime(float frac) { return 0.001f * std::pow(10000.f, qaClamp01(frac)); }
static bool qaParseFloat(const std::string& s, float* out) {
	const char* c = s.c_str();
	while (*c && !((*c >= '0' && *c <= '9') || *c == '-' || *c == '+')) c++;
	if (!*c) return false;
	char* end = nullptr;
	float v = std::strtof(c, &end);
	if (end == c || !std::isfinite(v)) return false;
	*out = v;
	return true;
}

struct QuadADSR : Module {
	enum ParamId {
		ENV1_LOOP_PARAM, ENV1_A_PARAM, ENV1_A_ATTEN_PARAM, ENV1_D_PARAM, ENV1_D_ATTEN_PARAM, ENV1_S_PARAM, ENV1_S_ATTEN_PARAM, ENV1_R_PARAM, ENV1_R_ATTEN_PARAM,
		ENV2_LOOP_PARAM, ENV2_A_PARAM, ENV2_A_ATTEN_PARAM, ENV2_D_PARAM, ENV2_D_ATTEN_PARAM, ENV2_S_PARAM, ENV2_S_ATTEN_PARAM, ENV2_R_PARAM, ENV2_R_ATTEN_PARAM,
		ENV3_LOOP_PARAM, ENV3_A_PARAM, ENV3_A_ATTEN_PARAM, ENV3_D_PARAM, ENV3_D_ATTEN_PARAM, ENV3_S_PARAM, ENV3_S_ATTEN_PARAM, ENV3_R_PARAM, ENV3_R_ATTEN_PARAM,
		ENV4_LOOP_PARAM, ENV4_A_PARAM, ENV4_A_ATTEN_PARAM, ENV4_D_PARAM, ENV4_D_ATTEN_PARAM, ENV4_S_PARAM, ENV4_S_ATTEN_PARAM, ENV4_R_PARAM, ENV4_R_ATTEN_PARAM,
		SELECTED_ENV_PARAM,
		EDIT_LOOP_PARAM, EDIT_A_PARAM, EDIT_A_ATTEN_PARAM, EDIT_D_PARAM, EDIT_D_ATTEN_PARAM, EDIT_S_PARAM, EDIT_S_ATTEN_PARAM, EDIT_R_PARAM, EDIT_R_ATTEN_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		ENV1_GATE_INPUT, ENV1_A_CV_INPUT, ENV1_D_CV_INPUT, ENV1_S_CV_INPUT, ENV1_R_CV_INPUT,
		ENV2_GATE_INPUT, ENV2_A_CV_INPUT, ENV2_D_CV_INPUT, ENV2_S_CV_INPUT, ENV2_R_CV_INPUT,
		ENV3_GATE_INPUT, ENV3_A_CV_INPUT, ENV3_D_CV_INPUT, ENV3_S_CV_INPUT, ENV3_R_CV_INPUT,
		ENV4_GATE_INPUT, ENV4_A_CV_INPUT, ENV4_D_CV_INPUT, ENV4_S_CV_INPUT, ENV4_R_CV_INPUT,
		INPUTS_LEN
	};
	enum OutputId { ENV1_OUTPUT, ENV2_OUTPUT, ENV3_OUTPUT, ENV4_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	// Stage indices: 0 Attack, 1 Decay, 2 Sustain, 3 Release.
	struct EnvState {
		int stage = 0; // 0 idle, 1 attack, 2 decay, 3 sustain, 4 release
		int seg = 0;
		float level = 0.f;
		dsp::SchmittTrigger gateTrig;
		void reset() {
			stage = 0;
			seg = 0;
			level = 0.f;
			gateTrig.reset();
		}
	};
	EnvState env[4];
	// Effective (with CV) fractions per envelope/stage, updated in
	// process() so the quantities speak effective values under CV.
	float effFrac[4][4];

	// Focused-lane editor storage (redesign 2026-12-19)
	int selectedEnv = 0;
	int lastSelectedEnv = -1;
	float stLoop[4] = {0.f,0.f,0.f,0.f};
	float stA[4] = {0.25f,0.25f,0.25f,0.25f};
	float stAAtten[4] = {1.f,1.f,1.f,1.f};
	float stD[4] = {0.575257f,0.575257f,0.575257f,0.575257f};
	float stDAtten[4] = {1.f,1.f,1.f,1.f};
	float stS[4] = {0.7f,0.7f,0.7f,0.7f};
	float stSAtten[4] = {1.f,1.f,1.f,1.f};
	float stR[4] = {0.619280f,0.619280f,0.619280f,0.619280f};
	float stRAtten[4] = {1.f,1.f,1.f,1.f};
	float lastEditLoop=std::numeric_limits<float>::quiet_NaN();
	float lastEditA=std::numeric_limits<float>::quiet_NaN();
	float lastEditAAtten=std::numeric_limits<float>::quiet_NaN();
	float lastEditD=std::numeric_limits<float>::quiet_NaN();
	float lastEditDAtten=std::numeric_limits<float>::quiet_NaN();
	float lastEditS=std::numeric_limits<float>::quiet_NaN();
	float lastEditSAtten=std::numeric_limits<float>::quiet_NaN();
	float lastEditR=std::numeric_limits<float>::quiet_NaN();
	float lastEditRAtten=std::numeric_limits<float>::quiet_NaN();

	struct TimeQuantity : ParamQuantity {
		int env = 0;
		int stage = 0; // 0 A, 1 D, 3 R
		float effSeconds() {
			auto* m = dynamic_cast<QuadADSR*>(module);
			int e = (env >= 0) ? env : (m ? m->selectedEnv : 0);
			float f = m ? m->effFrac[e][stage] : getValue();
			return qaFracTime(f);
		}
		std::string getDisplayValueString() override {
			float v = effSeconds();
			if (v < 1.f) return string::f("%.0f ms", (double) std::round(v * 1000.f));
			return string::f("%.2f s", (double) v);
		}
		float getDisplayValue() override { return effSeconds(); }
		void setDisplayValue(float v) override { setValue(qaTimeFrac(v)); }
		void setDisplayValueString(std::string s) override {
			float v = 0.f;
			if (!qaParseFloat(s, &v)) return;
			if (s.find("ms") != std::string::npos) v /= 1000.f;
			setDisplayValue(v);
		}
	};
	struct SustainQuantity : ParamQuantity {
		int env = 0;
		float effLevel() {
			auto* m = dynamic_cast<QuadADSR*>(module);
			int e = (env >= 0) ? env : (m ? m->selectedEnv : 0);
			return m ? m->effFrac[e][2] : getValue();
		}
		std::string getDisplayValueString() override {
			return string::f("%.0f%%", (double) std::round(qaClamp01(effLevel()) * 100.f));
		}
		float getDisplayValue() override { return qaClamp01(effLevel()) * 100.f; }
		void setDisplayValue(float v) override { setValue(qaClamp01(v / 100.f)); }
		void setDisplayValueString(std::string s) override {
			float v = 0.f;
			if (!qaParseFloat(s, &v)) return;
			setDisplayValue(v);
		}
	};
	struct AttenQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			return string::f("%.0f%%", (double) std::round(getValue() * 100.f));
		}
		float getDisplayValue() override { return getValue() * 100.f; }
		void setDisplayValue(float v) override {
			float p = v / 100.f;
			setValue(p < -1.f ? -1.f : (p > 1.f ? 1.f : p));
		}
		void setDisplayValueString(std::string s) override {
			float v = 0.f;
			if (!qaParseFloat(s, &v)) return;
			setDisplayValue(v);
		}
	};

	void resetEffDefaults() {
		for (int e = 0; e < 4; e++) {
			effFrac[e][0] = qaTimeFrac(0.01f);
			effFrac[e][1] = qaTimeFrac(0.2f);
			effFrac[e][2] = 0.7f;
			effFrac[e][3] = qaTimeFrac(0.3f);
		}
	}

	QuadADSR() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		resetEffDefaults();
		configSwitch(ENV1_LOOP_PARAM, 0.f, 1.f, 0.f, "Envelope 1 Loop", {"Off", "On"});
		configInput(ENV1_GATE_INPUT, "Envelope 1 Gate Input");
		configParam<TimeQuantity>(ENV1_A_PARAM, 0.f, 1.f, 0.250000f, "Envelope 1 Attack");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV1_A_PARAM))) { q->env = 0; q->stage = 0; }
		configParam<AttenQuantity>(ENV1_A_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 1 Attack CV Amount");
		configInput(ENV1_A_CV_INPUT, "Envelope 1 Attack CV Input");
		configParam<TimeQuantity>(ENV1_D_PARAM, 0.f, 1.f, 0.575257f, "Envelope 1 Decay");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV1_D_PARAM))) { q->env = 0; q->stage = 1; }
		configParam<AttenQuantity>(ENV1_D_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 1 Decay CV Amount");
		configInput(ENV1_D_CV_INPUT, "Envelope 1 Decay CV Input");
		configParam<SustainQuantity>(ENV1_S_PARAM, 0.f, 1.f, 0.7f, "Envelope 1 Sustain");
		if (auto* q = dynamic_cast<SustainQuantity*>(getParamQuantity(ENV1_S_PARAM))) q->env = 0;
		configParam<AttenQuantity>(ENV1_S_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 1 Sustain CV Amount");
		configInput(ENV1_S_CV_INPUT, "Envelope 1 Sustain CV Input");
		configParam<TimeQuantity>(ENV1_R_PARAM, 0.f, 1.f, 0.619280f, "Envelope 1 Release");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV1_R_PARAM))) { q->env = 0; q->stage = 3; }
		configParam<AttenQuantity>(ENV1_R_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 1 Release CV Amount");
		configInput(ENV1_R_CV_INPUT, "Envelope 1 Release CV Input");
		configOutput(ENV1_OUTPUT, "Envelope 1 Output");
		configSwitch(ENV2_LOOP_PARAM, 0.f, 1.f, 0.f, "Envelope 2 Loop", {"Off", "On"});
		configInput(ENV2_GATE_INPUT, "Envelope 2 Gate Input");
		configParam<TimeQuantity>(ENV2_A_PARAM, 0.f, 1.f, 0.250000f, "Envelope 2 Attack");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV2_A_PARAM))) { q->env = 1; q->stage = 0; }
		configParam<AttenQuantity>(ENV2_A_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 2 Attack CV Amount");
		configInput(ENV2_A_CV_INPUT, "Envelope 2 Attack CV Input");
		configParam<TimeQuantity>(ENV2_D_PARAM, 0.f, 1.f, 0.575257f, "Envelope 2 Decay");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV2_D_PARAM))) { q->env = 1; q->stage = 1; }
		configParam<AttenQuantity>(ENV2_D_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 2 Decay CV Amount");
		configInput(ENV2_D_CV_INPUT, "Envelope 2 Decay CV Input");
		configParam<SustainQuantity>(ENV2_S_PARAM, 0.f, 1.f, 0.7f, "Envelope 2 Sustain");
		if (auto* q = dynamic_cast<SustainQuantity*>(getParamQuantity(ENV2_S_PARAM))) q->env = 1;
		configParam<AttenQuantity>(ENV2_S_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 2 Sustain CV Amount");
		configInput(ENV2_S_CV_INPUT, "Envelope 2 Sustain CV Input");
		configParam<TimeQuantity>(ENV2_R_PARAM, 0.f, 1.f, 0.619280f, "Envelope 2 Release");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV2_R_PARAM))) { q->env = 1; q->stage = 3; }
		configParam<AttenQuantity>(ENV2_R_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 2 Release CV Amount");
		configInput(ENV2_R_CV_INPUT, "Envelope 2 Release CV Input");
		configOutput(ENV2_OUTPUT, "Envelope 2 Output");
		configSwitch(ENV3_LOOP_PARAM, 0.f, 1.f, 0.f, "Envelope 3 Loop", {"Off", "On"});
		configInput(ENV3_GATE_INPUT, "Envelope 3 Gate Input");
		configParam<TimeQuantity>(ENV3_A_PARAM, 0.f, 1.f, 0.250000f, "Envelope 3 Attack");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV3_A_PARAM))) { q->env = 2; q->stage = 0; }
		configParam<AttenQuantity>(ENV3_A_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 3 Attack CV Amount");
		configInput(ENV3_A_CV_INPUT, "Envelope 3 Attack CV Input");
		configParam<TimeQuantity>(ENV3_D_PARAM, 0.f, 1.f, 0.575257f, "Envelope 3 Decay");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV3_D_PARAM))) { q->env = 2; q->stage = 1; }
		configParam<AttenQuantity>(ENV3_D_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 3 Decay CV Amount");
		configInput(ENV3_D_CV_INPUT, "Envelope 3 Decay CV Input");
		configParam<SustainQuantity>(ENV3_S_PARAM, 0.f, 1.f, 0.7f, "Envelope 3 Sustain");
		if (auto* q = dynamic_cast<SustainQuantity*>(getParamQuantity(ENV3_S_PARAM))) q->env = 2;
		configParam<AttenQuantity>(ENV3_S_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 3 Sustain CV Amount");
		configInput(ENV3_S_CV_INPUT, "Envelope 3 Sustain CV Input");
		configParam<TimeQuantity>(ENV3_R_PARAM, 0.f, 1.f, 0.619280f, "Envelope 3 Release");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV3_R_PARAM))) { q->env = 2; q->stage = 3; }
		configParam<AttenQuantity>(ENV3_R_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 3 Release CV Amount");
		configInput(ENV3_R_CV_INPUT, "Envelope 3 Release CV Input");
		configOutput(ENV3_OUTPUT, "Envelope 3 Output");
		configSwitch(ENV4_LOOP_PARAM, 0.f, 1.f, 0.f, "Envelope 4 Loop", {"Off", "On"});
		configInput(ENV4_GATE_INPUT, "Envelope 4 Gate Input");
		configParam<TimeQuantity>(ENV4_A_PARAM, 0.f, 1.f, 0.250000f, "Envelope 4 Attack");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV4_A_PARAM))) { q->env = 3; q->stage = 0; }
		configParam<AttenQuantity>(ENV4_A_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 4 Attack CV Amount");
		configInput(ENV4_A_CV_INPUT, "Envelope 4 Attack CV Input");
		configParam<TimeQuantity>(ENV4_D_PARAM, 0.f, 1.f, 0.575257f, "Envelope 4 Decay");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV4_D_PARAM))) { q->env = 3; q->stage = 1; }
		configParam<AttenQuantity>(ENV4_D_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 4 Decay CV Amount");
		configInput(ENV4_D_CV_INPUT, "Envelope 4 Decay CV Input");
		configParam<SustainQuantity>(ENV4_S_PARAM, 0.f, 1.f, 0.7f, "Envelope 4 Sustain");
		if (auto* q = dynamic_cast<SustainQuantity*>(getParamQuantity(ENV4_S_PARAM))) q->env = 3;
		configParam<AttenQuantity>(ENV4_S_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 4 Sustain CV Amount");
		configInput(ENV4_S_CV_INPUT, "Envelope 4 Sustain CV Input");
		configParam<TimeQuantity>(ENV4_R_PARAM, 0.f, 1.f, 0.619280f, "Envelope 4 Release");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(ENV4_R_PARAM))) { q->env = 3; q->stage = 3; }
		configParam<AttenQuantity>(ENV4_R_ATTEN_PARAM, -1.f, 1.f, 1.f, "Envelope 4 Release CV Amount");
		configInput(ENV4_R_CV_INPUT, "Envelope 4 Release CV Input");
		configOutput(ENV4_OUTPUT, "Envelope 4 Output");

		// Focused editor (selected envelope)
		configSwitch(SELECTED_ENV_PARAM, 0.f, 3.f, 0.f, "Selected Envelope", {"Envelope 1", "Envelope 2", "Envelope 3", "Envelope 4"});
		configSwitch(EDIT_LOOP_PARAM, 0.f, 1.f, 0.f, "Loop", {"Off", "On"});
		configParam<TimeQuantity>(EDIT_A_PARAM, 0.f, 1.f, 0.250000f, "Attack");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(EDIT_A_PARAM))) { q->env = -1; q->stage = 0; }
		configParam<AttenQuantity>(EDIT_A_ATTEN_PARAM, -1.f, 1.f, 1.f, "Attack CV Amount");
		configParam<TimeQuantity>(EDIT_D_PARAM, 0.f, 1.f, 0.575257f, "Decay");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(EDIT_D_PARAM))) { q->env = -1; q->stage = 1; }
		configParam<AttenQuantity>(EDIT_D_ATTEN_PARAM, -1.f, 1.f, 1.f, "Decay CV Amount");
		configParam<SustainQuantity>(EDIT_S_PARAM, 0.f, 1.f, 0.7f, "Sustain");
		if (auto* q = dynamic_cast<SustainQuantity*>(getParamQuantity(EDIT_S_PARAM))) q->env = -1;
		configParam<AttenQuantity>(EDIT_S_ATTEN_PARAM, -1.f, 1.f, 1.f, "Sustain CV Amount");
		configParam<TimeQuantity>(EDIT_R_PARAM, 0.f, 1.f, 0.619280f, "Release");
		if (auto* q = dynamic_cast<TimeQuantity*>(getParamQuantity(EDIT_R_PARAM))) { q->env = -1; q->stage = 3; }
		configParam<AttenQuantity>(EDIT_R_ATTEN_PARAM, -1.f, 1.f, 1.f, "Release CV Amount");
	}

	static float segCoeff(float sec, float sr) {
		float t = std::max(sec, 0.001f);
		return 1.f - std::exp(-4.f / (t * std::max(sr, 1.f)));
	}
	static int segSamples(float sec, float sr) {
		return std::max(1, (int) std::round(std::max(sec, 0.001f) * sr));
	}

	void onReset() override {
		Module::onReset();
		for (int e = 0; e < 4; e++) {
			env[e].reset();
			stLoop[e]=0.f; stA[e]=0.25f; stAAtten[e]=1.f; stD[e]=0.575257f; stDAtten[e]=1.f; stS[e]=0.7f; stSAtten[e]=1.f; stR[e]=0.619280f; stRAtten[e]=1.f;
		}
		resetEffDefaults();
		selectedEnv = 0; lastSelectedEnv = -1;
		params[SELECTED_ENV_PARAM].setValue(0.f);
		params[EDIT_LOOP_PARAM].setValue(0.f);
		params[EDIT_A_PARAM].setValue(stA[0]); params[EDIT_A_ATTEN_PARAM].setValue(stAAtten[0]);
		params[EDIT_D_PARAM].setValue(stD[0]); params[EDIT_D_ATTEN_PARAM].setValue(stDAtten[0]);
		params[EDIT_S_PARAM].setValue(stS[0]); params[EDIT_S_ATTEN_PARAM].setValue(stSAtten[0]);
		params[EDIT_R_PARAM].setValue(stR[0]); params[EDIT_R_ATTEN_PARAM].setValue(stRAtten[0]);
		lastEditLoop=0.f; lastEditA=stA[0]; lastEditAAtten=1.f; lastEditD=stD[0]; lastEditDAtten=1.f; lastEditS=stS[0]; lastEditSAtten=1.f; lastEditR=stR[0]; lastEditRAtten=1.f;
	}

	void syncFocusedEditor() {
		int sel = (int)std::round(params[SELECTED_ENV_PARAM].getValue());
		sel = sel < 0 ? 0 : (sel > 3 ? 3 : sel);
		if (sel != lastSelectedEnv) {
			selectedEnv = sel;
			params[EDIT_LOOP_PARAM].setValue(stLoop[sel]);
			params[EDIT_A_PARAM].setValue(stA[sel]); params[EDIT_A_ATTEN_PARAM].setValue(stAAtten[sel]);
			params[EDIT_D_PARAM].setValue(stD[sel]); params[EDIT_D_ATTEN_PARAM].setValue(stDAtten[sel]);
			params[EDIT_S_PARAM].setValue(stS[sel]); params[EDIT_S_ATTEN_PARAM].setValue(stSAtten[sel]);
			params[EDIT_R_PARAM].setValue(stR[sel]); params[EDIT_R_ATTEN_PARAM].setValue(stRAtten[sel]);
			lastSelectedEnv = sel;
			lastEditLoop=stLoop[sel]; lastEditA=stA[sel]; lastEditAAtten=stAAtten[sel]; lastEditD=stD[sel]; lastEditDAtten=stDAtten[sel]; lastEditS=stS[sel]; lastEditSAtten=stSAtten[sel]; lastEditR=stR[sel]; lastEditRAtten=stRAtten[sel];
			return;
		}
		selectedEnv = sel;
		auto syncF = [&](int pid, float& last, float& dst, float lo, float hi) {
			float v = qaSan(params[pid].getValue());
			v = v < lo ? lo : (v > hi ? hi : v);
			if (!std::isfinite(last) || v != last) { dst = v; last = v; }
		};
		syncF(EDIT_LOOP_PARAM,lastEditLoop,stLoop[sel],0.f,1.f);
		syncF(EDIT_A_PARAM,lastEditA,stA[sel],0.f,1.f); syncF(EDIT_A_ATTEN_PARAM,lastEditAAtten,stAAtten[sel],-1.f,1.f);
		syncF(EDIT_D_PARAM,lastEditD,stD[sel],0.f,1.f); syncF(EDIT_D_ATTEN_PARAM,lastEditDAtten,stDAtten[sel],-1.f,1.f);
		syncF(EDIT_S_PARAM,lastEditS,stS[sel],0.f,1.f); syncF(EDIT_S_ATTEN_PARAM,lastEditSAtten,stSAtten[sel],-1.f,1.f);
		syncF(EDIT_R_PARAM,lastEditR,stR[sel],0.f,1.f); syncF(EDIT_R_ATTEN_PARAM,lastEditRAtten,stRAtten[sel],-1.f,1.f);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "selectedEnv", json_integer(selectedEnv));
		auto arr = [&](const char* name, float* vals) {
			json_t* a = json_array();
			for (int e = 0; e < 4; e++) json_array_append_new(a, json_real(vals[e]));
			json_object_set_new(rootJ, name, a);
		};
		arr("loop", stLoop); arr("a", stA); arr("aAtten", stAAtten); arr("d", stD); arr("dAtten", stDAtten); arr("s", stS); arr("sAtten", stSAtten); arr("r", stR); arr("rAtten", stRAtten);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		if (!rootJ) return;
		auto getA = [&](const char* name, float* vals, float lo, float hi, bool fromLegacy, int (*legacyId)(int), float def) {
			json_t* a = json_object_get(rootJ, name);
			for (int e = 0; e < 4; e++) {
				float v = def;
				if (a && json_is_array(a)) {
					json_t* it = json_array_get(a, e);
					if (it && json_is_number(it)) v = (float)json_number_value(it);
					else if (fromLegacy) v = params[legacyId(e)].getValue();
				} else if (fromLegacy) {
					v = params[legacyId(e)].getValue();
				}
				vals[e] = v < lo ? lo : (v > hi ? hi : v);
			}
		};
		getA("loop", stLoop, 0.f, 1.f, true, [](int e){ static const int ids[4]={ENV1_LOOP_PARAM,ENV2_LOOP_PARAM,ENV3_LOOP_PARAM,ENV4_LOOP_PARAM}; return ids[e]; }, 0.f);
		getA("a", stA, 0.f, 1.f, true, [](int e){ static const int ids[4]={ENV1_A_PARAM,ENV2_A_PARAM,ENV3_A_PARAM,ENV4_A_PARAM}; return ids[e]; }, 0.25f);
		getA("aAtten", stAAtten, -1.f, 1.f, true, [](int e){ static const int ids[4]={ENV1_A_ATTEN_PARAM,ENV2_A_ATTEN_PARAM,ENV3_A_ATTEN_PARAM,ENV4_A_ATTEN_PARAM}; return ids[e]; }, 1.f);
		getA("d", stD, 0.f, 1.f, true, [](int e){ static const int ids[4]={ENV1_D_PARAM,ENV2_D_PARAM,ENV3_D_PARAM,ENV4_D_PARAM}; return ids[e]; }, 0.575257f);
		getA("dAtten", stDAtten, -1.f, 1.f, true, [](int e){ static const int ids[4]={ENV1_D_ATTEN_PARAM,ENV2_D_ATTEN_PARAM,ENV3_D_ATTEN_PARAM,ENV4_D_ATTEN_PARAM}; return ids[e]; }, 1.f);
		getA("s", stS, 0.f, 1.f, true, [](int e){ static const int ids[4]={ENV1_S_PARAM,ENV2_S_PARAM,ENV3_S_PARAM,ENV4_S_PARAM}; return ids[e]; }, 0.7f);
		getA("sAtten", stSAtten, -1.f, 1.f, true, [](int e){ static const int ids[4]={ENV1_S_ATTEN_PARAM,ENV2_S_ATTEN_PARAM,ENV3_S_ATTEN_PARAM,ENV4_S_ATTEN_PARAM}; return ids[e]; }, 1.f);
		getA("r", stR, 0.f, 1.f, true, [](int e){ static const int ids[4]={ENV1_R_PARAM,ENV2_R_PARAM,ENV3_R_PARAM,ENV4_R_PARAM}; return ids[e]; }, 0.619280f);
		getA("rAtten", stRAtten, -1.f, 1.f, true, [](int e){ static const int ids[4]={ENV1_R_ATTEN_PARAM,ENV2_R_ATTEN_PARAM,ENV3_R_ATTEN_PARAM,ENV4_R_ATTEN_PARAM}; return ids[e]; }, 1.f);
		json_t* sc = json_object_get(rootJ, "selectedEnv");
		if (sc && json_is_number(sc)) selectedEnv = (int)json_integer_value(sc);
		selectedEnv = selectedEnv < 0 ? 0 : (selectedEnv > 3 ? 3 : selectedEnv);
		params[SELECTED_ENV_PARAM].setValue((float)selectedEnv);
		lastSelectedEnv = -1;
	}

	void process(const ProcessArgs& args) override {
		float sr = args.sampleRate > 0.f ? args.sampleRate : 44100.f;
		static const int gateIds[4] = {ENV1_GATE_INPUT, ENV2_GATE_INPUT, ENV3_GATE_INPUT, ENV4_GATE_INPUT};
		static const int outIds[4] = {ENV1_OUTPUT, ENV2_OUTPUT, ENV3_OUTPUT, ENV4_OUTPUT};
		static const int cvIds[4][4] = {{ENV1_A_CV_INPUT, ENV1_D_CV_INPUT, ENV1_S_CV_INPUT, ENV1_R_CV_INPUT}, {ENV2_A_CV_INPUT, ENV2_D_CV_INPUT, ENV2_S_CV_INPUT, ENV2_R_CV_INPUT}, {ENV3_A_CV_INPUT, ENV3_D_CV_INPUT, ENV3_S_CV_INPUT, ENV3_R_CV_INPUT}, {ENV4_A_CV_INPUT, ENV4_D_CV_INPUT, ENV4_S_CV_INPUT, ENV4_R_CV_INPUT}};
		syncFocusedEditor();
		for (int e = 0; e < 4; e++) {
			EnvState& st = env[e];
			float gateV = qaSan(inputs[gateIds[e]].getVoltage());
			bool gateRise = st.gateTrig.process(gateV);
			bool gateHigh = st.gateTrig.isHigh();
			bool loopOn = stLoop[e] > 0.5f;

			float knobVals[4] = {stA[e], stD[e], stS[e], stR[e]};
			float attenVals[4] = {stAAtten[e], stDAtten[e], stSAtten[e], stRAtten[e]};
			float sec[4] = {0.001f, 0.001f, 0.f, 0.001f};
			float sustain = 0.f;
			for (int s = 0; s < 4; s++) {
				float knob = qaSan(knobVals[s]);
				float attn = qaSan(attenVals[s]);
				attn = attn < -1.f ? -1.f : (attn > 1.f ? 1.f : attn);
				float cv = inputs[cvIds[e][s]].isConnected() ? qaSan(inputs[cvIds[e][s]].getVoltage()) : 0.f;
				cv = cv < -5.f ? -5.f : (cv > 5.f ? 5.f : cv);
				float eff = qaClamp01(knob + attn * cv / 5.f);
				effFrac[e][s] = eff;
				if (s == 2)
					sustain = eff;
				else
					sec[s] = qaFracTime(eff);
			}

			if (gateRise) {
				st.stage = 1;
				st.seg = 0;
			} else if (!gateHigh && st.stage >= 1 && st.stage <= 3) {
				st.stage = 4;
				st.seg = 0;
			}

			switch (st.stage) {
				case 1: {
					float c = segCoeff(sec[0], sr);
					st.level += c * (1.f - st.level);
					if (++st.seg >= segSamples(sec[0], sr) || st.level >= 0.999f) {
						st.level = 1.f;
						st.stage = 2;
						st.seg = 0;
					}
					break;
				}
				case 2: {
					float c = segCoeff(sec[1], sr);
					st.level += c * (sustain - st.level);
					if (++st.seg >= segSamples(sec[1], sr) || std::fabs(st.level - sustain) < 0.001f) {
						st.level = sustain;
						st.seg = 0;
						if (loopOn && gateHigh) {
							st.stage = 1;
						} else {
							st.stage = 3;
						}
					}
					break;
				}
				case 3: {
					st.level = sustain;
					break;
				}
				case 4: {
					float c = segCoeff(sec[3], sr);
					st.level += c * (0.f - st.level);
					if (++st.seg >= segSamples(sec[3], sr) || st.level <= 0.001f) {
						st.level = 0.f;
						st.stage = 0;
						st.seg = 0;
					}
					break;
				}
				default: {
					st.level = 0.f;
					break;
				}
			}
			st.level = qaClamp01(qaSan(st.level));
			outputs[outIds[e]].setVoltage(st.level * 10.f);
		}
	}
};

struct QuadADSRWidget : ModuleWidget {
	QuadADSRWidget(QuadADSR* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/QuadADSR.svg")));

		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Focused editor (selected envelope)
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(30.f, 42.f), module, QuadADSR::SELECTED_ENV_PARAM));
		addParam(createParamCentered<CKSS>(Vec(80.f, 42.f), module, QuadADSR::EDIT_LOOP_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(130.f, 42.f), module, QuadADSR::EDIT_A_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(180.f, 42.f), module, QuadADSR::EDIT_A_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(230.f, 42.f), module, QuadADSR::EDIT_D_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(280.f, 42.f), module, QuadADSR::EDIT_D_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(330.f, 42.f), module, QuadADSR::EDIT_S_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(380.f, 42.f), module, QuadADSR::EDIT_S_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(430.f, 42.f), module, QuadADSR::EDIT_R_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(480.f, 42.f), module, QuadADSR::EDIT_R_ATTEN_PARAM));

		// Per-envelope patch points (all visible)
		addInput(createInputCentered<PJ301MPort>(Vec(30.f, 110.f), module, QuadADSR::ENV1_GATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(130.f, 110.f), module, QuadADSR::ENV1_A_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(230.f, 110.f), module, QuadADSR::ENV1_D_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(330.f, 110.f), module, QuadADSR::ENV1_S_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(430.f, 110.f), module, QuadADSR::ENV1_R_CV_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(530.f, 110.f), module, QuadADSR::ENV1_OUTPUT));

		addInput(createInputCentered<PJ301MPort>(Vec(30.f, 180.f), module, QuadADSR::ENV2_GATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(130.f, 180.f), module, QuadADSR::ENV2_A_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(230.f, 180.f), module, QuadADSR::ENV2_D_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(330.f, 180.f), module, QuadADSR::ENV2_S_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(430.f, 180.f), module, QuadADSR::ENV2_R_CV_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(530.f, 180.f), module, QuadADSR::ENV2_OUTPUT));

		addInput(createInputCentered<PJ301MPort>(Vec(30.f, 250.f), module, QuadADSR::ENV3_GATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(130.f, 250.f), module, QuadADSR::ENV3_A_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(230.f, 250.f), module, QuadADSR::ENV3_D_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(330.f, 250.f), module, QuadADSR::ENV3_S_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(430.f, 250.f), module, QuadADSR::ENV3_R_CV_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(530.f, 250.f), module, QuadADSR::ENV3_OUTPUT));

		addInput(createInputCentered<PJ301MPort>(Vec(30.f, 320.f), module, QuadADSR::ENV4_GATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(130.f, 320.f), module, QuadADSR::ENV4_A_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(230.f, 320.f), module, QuadADSR::ENV4_D_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(330.f, 320.f), module, QuadADSR::ENV4_S_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(430.f, 320.f), module, QuadADSR::ENV4_R_CV_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(530.f, 320.f), module, QuadADSR::ENV4_OUTPUT));
	}
};

Model* modelQuadADSR = createModel<QuadADSR, QuadADSRWidget>("QuadADSR");
