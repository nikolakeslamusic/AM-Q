#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Parameters.h"
#include "DSP/TransientSplitter.h"
#include "DSP/EQBand.h"
#include "DSP/LinearPhaseEngine.h"
#include "DSP/AnalyzerFifo.h"
#include "DSP/ConsoleDrive.h"


/** Pro-Q style undo: one step = one whole user action (snapshot of the full state taken
    when a gesture starts), instead of every small parameter move. */
class SnapshotUndo
{
public:
    void attach (juce::AudioProcessorValueTreeState& s) { st = &s; }
    /** GUI frame: catches every change that did not start its own transaction (mouse wheel,
        typed values, keys...). Pro-Q style grouping: consecutive changes of the same control(s)
        are ONE undo step (e.g. wheel 6.5 -> 7.2, undo -> 6.5), until another action starts. */
    void refreshIdle (bool mouseHeld)
    {
        if (st == nullptr) return;
        auto cur = st->copyState();
        if (mouseHeld)
        {
            // clicks/drags push their own snapshot at mouse-down; the whole drag is one step
            idle = cur;
            lastKey = "#mouse";
            return;
        }
        if (idle.isValid() && ! cur.isEquivalentTo (idle))
        {
            const double t = juce::Time::getMillisecondCounterHiRes();
            const auto key = changedKey (idle, cur);
            if (key != lastKey)
                push (idle);                       // state before this run of changes
            lastKey = key;
            lastChange = t;
        }
        idle = cur;
    }
    /** Kept for callers: the frame check does the work now. */
    void wheelTouched() {}
    /** Slider drag start. JUCE also fires this for every mouse-wheel tick: only a real
        mouse press starts a new step (wheel runs are grouped by refreshIdle). */
    void beginMouseGesture()
    {
        if (juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
            beginNewTransaction();
    }
    void beginNewTransaction (const juce::String& = {})
    {
        if (st == nullptr) return;
        push (st->copyState());
        lastKey = {};                              // a new explicit action: next change starts a new step
    }
    void push (const juce::ValueTree& now)
    {
        if (! undoStack.empty() && undoStack.back().isEquivalentTo (now)) return;
        undoStack.push_back (now);
        if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void undo() { step (undoStack, redoStack); }
    void redo() { step (redoStack, undoStack); }
    void clearUndoHistory() { undoStack.clear(); redoStack.clear(); if (st != nullptr) idle = st->copyState(); }
private:
    void step (std::vector<juce::ValueTree>& from, std::vector<juce::ValueTree>& to)
    {
        if (st == nullptr) return;
        auto now = st->copyState();
        while (! from.empty() && from.back().isEquivalentTo (now)) from.pop_back();   // skip no-op snapshots
        if (from.empty()) return;
        to.push_back (now);
        st->replaceState (from.back());
        from.pop_back();
        idle = st->copyState();   // not a new user change
        lastKey = {};
    }
    static juce::String changedKey (const juce::ValueTree& a, const juce::ValueTree& b)
    {
        if (a.getNumChildren() != b.getNumChildren()) return "*";
        juce::String k;
        for (int i = 0; i < a.getNumChildren(); ++i)
        {
            const auto ca = a.getChild (i), cb = b.getChild (i);
            if (! ca.isEquivalentTo (cb))
                k << ca.getProperty ("id", ca.getType().toString()).toString() << ";";
        }
        for (int i = 0; i < a.getNumProperties(); ++i)
            if (a.getProperty (a.getPropertyName (i)) != b.getProperty (a.getPropertyName (i)))
                k << a.getPropertyName (i).toString() << ";";
        return k;
    }

    static constexpr double kGroupGapMs = 2500.0;
    juce::AudioProcessorValueTreeState* st = nullptr;
    juce::ValueTree idle;
    juce::String lastKey;
    double lastChange = 0.0;
    std::vector<juce::ValueTree> undoStack, redoStack;
};

class StructQAudioProcessor : public juce::AudioProcessor
{
public:
    StructQAudioProcessor();
    ~StructQAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
    void resetDSP();
    juce::int64 silentInSamples = 0;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- shared with the editor ----
    SnapshotUndo undoManager;
    juce::AudioProcessorValueTreeState apvts;
    sq::AnalyzerFifo preFifo, postFifo, scFifo;

    sq::BandParams getBandParams (int band) const noexcept;
    float getBandDynamicOffset (int band) const noexcept { return bands[(size_t) band].getDynamicGainOffset(); }
    float getTransientActivity() const noexcept { return tsActivity.load (std::memory_order_relaxed); }
    /** GUI: returns the peak since the last call and resets it. */
    float takeOutputPeak (int ch) noexcept;
    float getAutoGainDB() const noexcept { return autoGainDB.load (std::memory_order_relaxed); }
    double getDisplaySampleRate() const noexcept { const auto r = getSampleRate(); return r > 0.0 ? r : 48000.0; }

    std::atomic<int> editorWidth { 1200 }, editorHeight { 700 };

    /** True while the host feeds the side-chain input. */
    bool isSidechainConnected() const noexcept { return scConnected.load (std::memory_order_relaxed); }

    /** Band audition (solo): -1 = off. */
    std::atomic<int> soloBand { -1 };

    /** Gain scale (1 = 100 %), applied to all band gains. */
    float getGainScale() const noexcept { return pGainScale->load() / 100.0f; }

    // ---- A/B compare (message thread) ----
    int getCurrentSlot() const noexcept { return currentSlot; }
    void switchToSlot (int slot);
    void copyCurrentToOtherSlot();

private:
    struct BandPtrs
    {
        std::atomic<float>* active = nullptr; std::atomic<float>* bypass = nullptr;
        std::atomic<float>* freq = nullptr;   std::atomic<float>* gain = nullptr;
        std::atomic<float>* q = nullptr;      std::atomic<float>* type = nullptr;
        std::atomic<float>* slope = nullptr;  std::atomic<float>* chan = nullptr;
        std::atomic<float>* place = nullptr;  std::atomic<float>* dyn = nullptr;
        std::atomic<float>* thr = nullptr;    std::atomic<float>* range = nullptr;
        std::atomic<float>* sc = nullptr;
    };

    void processChunk (float* L, float* R, const float* scL, const float* scR, int n) noexcept;
    void processSolo (float* L, float* R, int n) noexcept;
    void updateAutoGain() noexcept;

    std::array<BandPtrs, sq::kNumBands> bp;
    std::atomic<float>* pOut = nullptr; std::atomic<float>* pAuto = nullptr;
    std::atomic<float>* pInv = nullptr; std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pSens = nullptr; std::atomic<float>* pSmooth = nullptr;
    std::atomic<float>* pBal = nullptr;
    std::atomic<float>* pGainScale = nullptr;
    std::atomic<float>* pDriveAmt = nullptr; std::atomic<float>* pDriveType = nullptr; std::atomic<float>* pDriveMix = nullptr;

    sq::ConsoleDrive drive, eqColour;
    std::atomic<float>* pAnalogEq = nullptr;
    std::atomic<float>* pTsOn = nullptr;
    bool tsWasOn = false;

    // solo
    int lastSolo = -1;
    sq::BiquadCoeffs soloC[2];
    sq::BiquadState soloS[2][2];

    // A/B
    juce::ValueTree slots[2];
    int currentSlot = 0;

    std::array<sq::EQBand, sq::kNumBands> bands;
    std::array<sq::BandParams, sq::kNumBands> lastParams;
    sq::TransientSplitter splitter;
    sq::LinearPhaseEngine lpEngine;
    sq::LPSnapshot lastSnapshot;
    bool snapshotValid = false;

    juce::AudioBuffer<float> work; // 0 tL, 1 tR, 2 sL, 3 sR, 4 mono R, 5 scratch, 6-9 solo copies
    int chunkCap = 512;
    double fs = 48000.0;
    int lastMode = -1;

    juce::SmoothedValue<float> outGainSm, gTSm, gSSm;
    std::atomic<bool> scConnected { false };
    std::atomic<float> autoGainDB { 0.0f }, tsActivity { 0.0f }, outPeakL { 0.0f }, outPeakR { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StructQAudioProcessor)
};
