#include "plugin.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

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

	struct TimeQuantity : ParamQuantity {
		int env = 0;
		int stage = 0; // 0 A, 1 D, 3 R
		float effSeconds() {
			auto* m = dynamic_cast<QuadADSR*>(module);
			float f = m ? m->effFrac[env][stage] : getValue();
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
			return m ? m->effFrac[env][2] : getValue();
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
		for (int e = 0; e < 4; e++) env[e].reset();
		resetEffDefaults();
	}

	void process(const ProcessArgs& args) override {
		float sr = args.sampleRate > 0.f ? args.sampleRate : 44100.f;
		static const int loopIds[4] = {ENV1_LOOP_PARAM, ENV2_LOOP_PARAM, ENV3_LOOP_PARAM, ENV4_LOOP_PARAM};
		static const int gateIds[4] = {ENV1_GATE_INPUT, ENV2_GATE_INPUT, ENV3_GATE_INPUT, ENV4_GATE_INPUT};
		static const int outIds[4] = {ENV1_OUTPUT, ENV2_OUTPUT, ENV3_OUTPUT, ENV4_OUTPUT};
		static const int knobIds[4][4] = {{ENV1_A_PARAM, ENV1_D_PARAM, ENV1_S_PARAM, ENV1_R_PARAM}, {ENV2_A_PARAM, ENV2_D_PARAM, ENV2_S_PARAM, ENV2_R_PARAM}, {ENV3_A_PARAM, ENV3_D_PARAM, ENV3_S_PARAM, ENV3_R_PARAM}, {ENV4_A_PARAM, ENV4_D_PARAM, ENV4_S_PARAM, ENV4_R_PARAM}};
		static const int attenIds[4][4] = {{ENV1_A_ATTEN_PARAM, ENV1_D_ATTEN_PARAM, ENV1_S_ATTEN_PARAM, ENV1_R_ATTEN_PARAM}, {ENV2_A_ATTEN_PARAM, ENV2_D_ATTEN_PARAM, ENV2_S_ATTEN_PARAM, ENV2_R_ATTEN_PARAM}, {ENV3_A_ATTEN_PARAM, ENV3_D_ATTEN_PARAM, ENV3_S_ATTEN_PARAM, ENV3_R_ATTEN_PARAM}, {ENV4_A_ATTEN_PARAM, ENV4_D_ATTEN_PARAM, ENV4_S_ATTEN_PARAM, ENV4_R_ATTEN_PARAM}};
		static const int cvIds[4][4] = {{ENV1_A_CV_INPUT, ENV1_D_CV_INPUT, ENV1_S_CV_INPUT, ENV1_R_CV_INPUT}, {ENV2_A_CV_INPUT, ENV2_D_CV_INPUT, ENV2_S_CV_INPUT, ENV2_R_CV_INPUT}, {ENV3_A_CV_INPUT, ENV3_D_CV_INPUT, ENV3_S_CV_INPUT, ENV3_R_CV_INPUT}, {ENV4_A_CV_INPUT, ENV4_D_CV_INPUT, ENV4_S_CV_INPUT, ENV4_R_CV_INPUT}};
		for (int e = 0; e < 4; e++) {
			EnvState& st = env[e];
			float gateV = qaSan(inputs[gateIds[e]].getVoltage());
			bool gateRise = st.gateTrig.process(gateV);
			bool gateHigh = st.gateTrig.isHigh();
			bool loopOn = params[loopIds[e]].getValue() > 0.5f;

			float sec[4] = {0.001f, 0.001f, 0.f, 0.001f};
			float sustain = 0.f;
			for (int s = 0; s < 4; s++) {
				float knob = qaSan(params[knobIds[e][s]].getValue());
				float attn = qaSan(params[attenIds[e][s]].getValue());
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
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, box.size.y - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, box.size.y - RACK_GRID_WIDTH)));

		addInput(createInputCentered<PJ301MPort>(Vec(30.f, 70.f), module, QuadADSR::ENV1_GATE_INPUT));
		addParam(createParamCentered<CKSS>(Vec(65.f, 70.f), module, QuadADSR::ENV1_LOOP_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(110.f, 70.f), module, QuadADSR::ENV1_A_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(140.f, 70.f), module, QuadADSR::ENV1_A_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(170.f, 70.f), module, QuadADSR::ENV1_A_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(230.f, 70.f), module, QuadADSR::ENV1_D_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(260.f, 70.f), module, QuadADSR::ENV1_D_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(290.f, 70.f), module, QuadADSR::ENV1_D_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(350.f, 70.f), module, QuadADSR::ENV1_S_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(380.f, 70.f), module, QuadADSR::ENV1_S_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(410.f, 70.f), module, QuadADSR::ENV1_S_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(470.f, 70.f), module, QuadADSR::ENV1_R_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(500.f, 70.f), module, QuadADSR::ENV1_R_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(530.f, 70.f), module, QuadADSR::ENV1_R_ATTEN_PARAM));
		addOutput(createOutputCentered<PJ301MPort>(Vec(600.f, 70.f), module, QuadADSR::ENV1_OUTPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(30.f, 152.f), module, QuadADSR::ENV2_GATE_INPUT));
		addParam(createParamCentered<CKSS>(Vec(65.f, 152.f), module, QuadADSR::ENV2_LOOP_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(110.f, 152.f), module, QuadADSR::ENV2_A_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(140.f, 152.f), module, QuadADSR::ENV2_A_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(170.f, 152.f), module, QuadADSR::ENV2_A_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(230.f, 152.f), module, QuadADSR::ENV2_D_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(260.f, 152.f), module, QuadADSR::ENV2_D_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(290.f, 152.f), module, QuadADSR::ENV2_D_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(350.f, 152.f), module, QuadADSR::ENV2_S_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(380.f, 152.f), module, QuadADSR::ENV2_S_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(410.f, 152.f), module, QuadADSR::ENV2_S_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(470.f, 152.f), module, QuadADSR::ENV2_R_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(500.f, 152.f), module, QuadADSR::ENV2_R_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(530.f, 152.f), module, QuadADSR::ENV2_R_ATTEN_PARAM));
		addOutput(createOutputCentered<PJ301MPort>(Vec(600.f, 152.f), module, QuadADSR::ENV2_OUTPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(30.f, 234.f), module, QuadADSR::ENV3_GATE_INPUT));
		addParam(createParamCentered<CKSS>(Vec(65.f, 234.f), module, QuadADSR::ENV3_LOOP_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(110.f, 234.f), module, QuadADSR::ENV3_A_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(140.f, 234.f), module, QuadADSR::ENV3_A_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(170.f, 234.f), module, QuadADSR::ENV3_A_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(230.f, 234.f), module, QuadADSR::ENV3_D_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(260.f, 234.f), module, QuadADSR::ENV3_D_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(290.f, 234.f), module, QuadADSR::ENV3_D_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(350.f, 234.f), module, QuadADSR::ENV3_S_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(380.f, 234.f), module, QuadADSR::ENV3_S_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(410.f, 234.f), module, QuadADSR::ENV3_S_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(470.f, 234.f), module, QuadADSR::ENV3_R_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(500.f, 234.f), module, QuadADSR::ENV3_R_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(530.f, 234.f), module, QuadADSR::ENV3_R_ATTEN_PARAM));
		addOutput(createOutputCentered<PJ301MPort>(Vec(600.f, 234.f), module, QuadADSR::ENV3_OUTPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(30.f, 316.f), module, QuadADSR::ENV4_GATE_INPUT));
		addParam(createParamCentered<CKSS>(Vec(65.f, 316.f), module, QuadADSR::ENV4_LOOP_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(110.f, 316.f), module, QuadADSR::ENV4_A_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(140.f, 316.f), module, QuadADSR::ENV4_A_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(170.f, 316.f), module, QuadADSR::ENV4_A_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(230.f, 316.f), module, QuadADSR::ENV4_D_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(260.f, 316.f), module, QuadADSR::ENV4_D_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(290.f, 316.f), module, QuadADSR::ENV4_D_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(350.f, 316.f), module, QuadADSR::ENV4_S_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(380.f, 316.f), module, QuadADSR::ENV4_S_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(410.f, 316.f), module, QuadADSR::ENV4_S_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(470.f, 316.f), module, QuadADSR::ENV4_R_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(500.f, 316.f), module, QuadADSR::ENV4_R_CV_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(530.f, 316.f), module, QuadADSR::ENV4_R_ATTEN_PARAM));
		addOutput(createOutputCentered<PJ301MPort>(Vec(600.f, 316.f), module, QuadADSR::ENV4_OUTPUT));
	}
};

Model* modelQuadADSR = createModel<QuadADSR, QuadADSRWidget>("QuadADSR");
