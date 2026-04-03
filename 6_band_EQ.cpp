// =============================================================================
// parametric_eq.cpp
// 6-Band Graphic EQ for Daisy Seed (libDaisy + DaisySP)
//
// Signal chain:
//   Audio In → DC Blocker → [6x Biquad bands in series] → Audio Out (L+R)
//
// Band layout (all frequencies and Q values are fixed):
//   Band 0 — Low Shelf   100  Hz  Q=0.707  — pot + MIDI CC 20
//   Band 1 — Peak        200  Hz  Q=1.4    — pot + MIDI CC 21
//   Band 2 — Peak        400  Hz  Q=1.4    — pot + MIDI CC 22
//   Band 3 — Peak        800 Hz  Q=1.4    — pot + MIDI CC 23
//   Band 4 — Peak        1600 Hz  Q=1.4    — pot + MIDI CC 24
//   Band 5 — High Shelf  3200 Hz  Q=1.4    — pot + MIDI CC 25
//   
//
// Hardware wiring (Daisy Seed ADC pins):
//   
//   ADC 0  (Pin 16) — Band 0 gain
//   ADC 1  (Pin 17) — Band 1 gain
//   ADC 2  (Pin 18) — Band 2 gain
//   ADC 3  (Pin 19) — Band 3 gain
//   ADC 4  (Pin 20) — Band 4 gain
//   ADC 5  (Pin 21) — Band 5 gain
//
// Build:
//   Requires libDaisy and DaisySP in sibling directories.
//   See https://github.com/electro-smith/DaisyExamples for Makefile template.
// =============================================================================

#include "daisy_seed.h"
#include "daisysp.h"
#include <cmath>

using namespace daisy;
using namespace daisysp;

// ---------------------------------------------------------------------------
// Biquad filter — self-contained implementation
//
// A biquad is a second-order filter described by this equation:
//   y[n] = b0*x[n] + b1*x[n-1] + b2*x[n-2] - a1*y[n-1] - a2*y[n-2]
//
// The five coefficients (b0, b1, b2, a1, a2) are computed differently
// depending on filter type (low shelf, high shelf, or peak), but the
// processing equation above is always the same.
// ---------------------------------------------------------------------------

class Biquad
{
  public:

    enum Type { LOW_SHELF, HIGH_SHELF, PEAK };

    Biquad() : b0(1.f), b1(0.f), b2(0.f), a1(0.f), a2(0.f),
               x1(0.f), x2(0.f), y1(0.f), y2(0.f) {}

    // Compute coefficients from human-readable parameters.
    // Call this whenever freq, Q, or gainDb changes — not inside the audio callback.
    void SetCoefficients(float freq, float Q, float gainDb, float samplerate, Type type)
    {
        // Convert dB gain to a linear amplitude ratio.
        // At 0 dB, A = 1.0 (no change). At +6 dB, A ≈ 2.0 (double amplitude).
        float A  = powf(10.f, gainDb / 40.f);

        // Normalise frequency to 0.0–1.0 range (radians per sample)
        float w0 = 2.f * M_PI * freq / samplerate;
        float cosw0 = cosf(w0);
        float sinw0 = sinf(w0);
        float alpha  = sinw0 / (2.f * Q);

        float a0; // used to normalise all other coefficients

        switch(type)
        {
            case LOW_SHELF:
                // Boosts or cuts frequencies below the corner frequency.
                // Formula from Audio EQ Cookbook (R. Bristow-Johnson)
                b0 =    A * ((A+1) - (A-1)*cosw0 + 2.f*sqrtf(A)*alpha);
                b1 =  2.f*A * ((A-1) - (A+1)*cosw0);
                b2 =    A * ((A+1) - (A-1)*cosw0 - 2.f*sqrtf(A)*alpha);
                a0 =         (A+1) + (A-1)*cosw0 + 2.f*sqrtf(A)*alpha;
                a1 =   -2.f * ((A-1) + (A+1)*cosw0);
                a2 =         (A+1) + (A-1)*cosw0 - 2.f*sqrtf(A)*alpha;
                break;

            case HIGH_SHELF:
                // Boosts or cuts frequencies above the corner frequency.
                b0 =    A * ((A+1) + (A-1)*cosw0 + 2.f*sqrtf(A)*alpha);
                b1 = -2.f*A * ((A-1) + (A+1)*cosw0);
                b2 =    A * ((A+1) + (A-1)*cosw0 - 2.f*sqrtf(A)*alpha);
                a0 =         (A+1) - (A-1)*cosw0 + 2.f*sqrtf(A)*alpha;
                a1 =    2.f * ((A-1) - (A+1)*cosw0);
                a2 =         (A+1) - (A-1)*cosw0 - 2.f*sqrtf(A)*alpha;
                break;

            case PEAK:
            default:
                // Boosts or cuts a band of frequencies around the centre frequency.
                b0 =  1.f + alpha * A;
                b1 = -2.f * cosw0;
                b2 =  1.f - alpha * A;
                a0 =  1.f + alpha / A;
                a1 = -2.f * cosw0;
                a2 =  1.f - alpha / A;
                break;
        }

        // Normalise all coefficients by a0 so the difference equation
        // doesn't need a division on every sample
        b0 /= a0;
        b1 /= a0;
        b2 /= a0;
        a1 /= a0;
        a2 /= a0;
    }

    // Process one sample through the filter.
    // This is the core biquad difference equation — called once per sample.
    inline float Process(float x)
    {
        float y = b0*x + b1*x1 + b2*x2 - a1*y1 - a2*y2;

        // Shift sample history along by one
        x2 = x1; x1 = x;
        y2 = y1; y1 = y;

        return y;
    }

  private:
    // Filter coefficients
    float b0, b1, b2, a1, a2;

    // Sample history (the "memory" of the filter)
    float x1, x2; // previous two input samples
    float y1, y2; // previous two output samples
};

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

static const int NUM_BANDS = 6;

static const float BAND_FREQ[NUM_BANDS] =
{
    100.f,    // Band 0 — low shelf
    200.f,    // Band 1 — peak
    400.f,    // Band 2 — peak
    800.f,   // Band 3 — peak
    1600.f,   // Band 4 — peak
    3200.f,   // Band 5 — high shelf
};

static const float BAND_Q[NUM_BANDS] =
{
    0.707f,   // Band 0 — low shelf
    1.4f,     // Band 1 — peak
    1.4f,     // Band 2 — peak
    1.4f,     // Band 3 — peak
    1.4f,     // Band 4 — peak
    0.707f     // Band 5 — high shelf
};

static const int BAND_CC[NUM_BANDS]  = { 20, 21, 22, 23, 24, 25 };
static const int BAND_PIN[NUM_BANDS] = { 16, 17, 18, 19, 20, 21 };

static const float MAX_GAIN_DB = 15.f;

// ---------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------

DaisySeed       hw;
MidiUartHandler midi;

DcBlock         dcBlock;
Biquad          bands[NUM_BANDS];

float           bandGainDb[NUM_BANDS] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };

enum class ParamSource { POT, MIDI };
ParamSource gainSource[NUM_BANDS] =
{
    ParamSource::POT, ParamSource::POT, ParamSource::POT, ParamSource::POT,
    ParamSource::POT, ParamSource::POT
};

float samplerate;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

inline float mapToDb(float v)
{
    return (v * 2.f - 1.f) * MAX_GAIN_DB;
}

Biquad::Type bandType(int i)
{
    if(i == 0)             return Biquad::LOW_SHELF;
    if(i == NUM_BANDS - 1) return Biquad::HIGH_SHELF;
    return Biquad::PEAK;
}

void updateBand(int i)
{
    bands[i].SetCoefficients(BAND_FREQ[i], BAND_Q[i], bandGainDb[i],
                             samplerate, bandType(i));
}

void updateAllBands()
{
    for(int i = 0; i < NUM_BANDS; i++)
        updateBand(i);
}

// ---------------------------------------------------------------------------
// MIDI handler
// ---------------------------------------------------------------------------

void handleMidiMessage(MidiEvent m)
{
    if(m.type != ControlChange)
        return;

    ControlChangeEvent cc = m.AsControlChange();
    float norm = cc.value / 127.f;

    for(int i = 0; i < NUM_BANDS; i++)
    {
        if(cc.control_number == BAND_CC[i])
        {
            bandGainDb[i] = mapToDb(norm);
            gainSource[i] = ParamSource::MIDI;
            updateBand(i);
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// Audio callback
// ---------------------------------------------------------------------------

void audioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    for(size_t i = 0; i < size; i++)
    {
        float sig = in[0][i];

        // DC blocker first, then all 6 EQ bands in series
        sig = dcBlock.Process(sig);
        for(int b = 0; b < NUM_BANDS; b++)
            sig = bands[b].Process(sig);

        out[0][i] = sig;
        out[1][i] = sig;
    }
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main(void)
{
    hw.Init();
    hw.SetAudioBlockSize(32);
    samplerate = hw.AudioSampleRate();

    // ADC init
    AdcChannelConfig adcCfg[NUM_BANDS];
    for(int i = 0; i < NUM_BANDS; i++)
        adcCfg[i].InitSingle(hw.GetPin(BAND_PIN[i]));
    hw.adc.Init(adcCfg, NUM_BANDS);
    hw.adc.Start();

    // MIDI init
    MidiUartHandler::Config midiCfg;
    midiCfg.transport_config.periph = UartHandler::Config::Peripheral::USART_1;
    midi.Init(midiCfg);
    midi.StartReceive();

    // Filter init
    dcBlock.Init(samplerate);
    updateAllBands();

    hw.StartAudio(audioCallback);

    while(1)
    {
        for(int i = 0; i < NUM_BANDS; i++)
        {
            if(gainSource[i] == ParamSource::POT)
            {
                float g = mapToDb(hw.adc.GetFloat(i));
                if(fabsf(g - bandGainDb[i]) > 0.05f)
                {
                    bandGainDb[i] = g;
                    updateBand(i);
                }
            }
        }

        midi.Listen();
        while(midi.HasEvents())
            handleMidiMessage(midi.PopEvent());

        System::Delay(1);
    }
}
