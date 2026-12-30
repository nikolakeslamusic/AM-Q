#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Parameters.h"
#include "DSP/TransientSplitter.h"
#include "DSP/EQBand.h"
#include "DSP/LinearPhaseEngine.h"
#include "DSP/AnalyzerFifo.h"
#include "DSP/ConsoleDrive.h"


/** Undo: one step = one whole action (a drag, a click, a run of the mouse wheel, a preset, an A/B switch).
    Only changes made in the window are recorded, automation is not. Holds both A/B settings. */
class SnapshotUndo : private juce::AudioProcessorParameter::Listener
{
public:
    ~SnapshotUndo() override
    {
        if (owner != nullptr) for (auto* p : owner->getParameters()) p->removeListener (this);
    }
    void attach (juce::AudioProcessorValueTreeState& s)
    {
        st = &s;
        owner = &s.processor;
        for (auto* p : owner->getParameters()) p->addListener (this);
        clearUndoHistory();
    }

    /** Every frame in which something changed (or the mouse button is down). */
    void refreshIdle (bool mouseHeld)
    {
        if (st == nullptr) return;
        if (stale.exchange (false)) { undoStack.clear(); redoStack.clear(); idle = st->copyState(); other = idle.createCopy(); rememberValues(); }
        if (! mouseHeld && gestures.load() <= 0) commit();         // a drag is finished when the button is up
    }
    bool wantsRefresh() const noexcept { return pending.load() || stale.load(); }
    /** The mouse wheel moves things in many small steps: together they are one action. */
    void wheelTouched() { wheel = true; }
    /** This action is a step even if it changes nothing. */
    void markStep() { moved = true; }
    /** A new action starts. */
    void beginNewTransaction (const juce::String& = {}) { commit(); lastWheel = 0.0; }
    void beginMouseGesture() {}

    bool canUndo() const { return ! undoStack.empty() || pending.load(); }
    bool canRedo() const { return ! redoStack.empty() && ! pending.load(); }
    void undo() { commit(); step (undoStack, redoStack); }
    void redo() { commit(); step (redoStack, undoStack); }
    /** A new session was loaded (any thread): both sides start with it. */
    void clearUndoHistory() { stale = true; }

    /** The selected bands belong to a step: set by the graph while the window is open. */
    std::function<juce::uint32()> getSelection;
    std::function<void (juce::uint32)> setSelection;

    int getSlot() const noexcept { return slot; }
    bool slotsDiffer() const noexcept { return differ; }
    void switchSlot()
    {
        commit();
        push();
        auto now = idle;
        st->replaceState (other.createCopy());
        other = now;
        slot = 1 - slot;
        settle();
    }
    void copyToOther()
    {
        commit();
        if (! differ) return;
        push();
        other = idle.createCopy();
        settle();
    }

private:
    struct Snapshot { juce::ValueTree state, other; int slot; juce::uint32 selection; };

    void push()
    {
        undoStack.push_back ({ idle, other, slot, idleSelection });
        if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
    void settle()
    {
        idle = st->copyState();
        idleSelection = getSelection ? getSelection() : 0;
        differ = ! idle.isEquivalentTo (other);
        pending = false;
        wheel = false;
        lastWheel = 0.0;
        moved = false;
        rememberValues();
    }
    void rememberValues()
    {
        const auto& params = owner->getParameters();
        idleValues.resize ((size_t) params.size());
        for (int i = 0; i < params.size(); ++i) idleValues[(size_t) i] = params[i]->getValue();
    }
    /** Turns what was changed since the last action into a step. */
    void commit()
    {
        const bool byHand = pending.exchange (false), byWheel = std::exchange (wheel, false);
        const bool cameBack = moved.exchange (false) && byHand && ! byWheel;   // dragged away and back: a step too
        auto now = st->copyState();
        if (now.isEquivalentTo (idle) && ! cameBack) return;
        if (byHand)
        {
            const double time = juce::Time::getMillisecondCounterHiRes();
            if (! byWheel || time - lastWheel > 470.0 || undoStack.empty()) push();
            else redoStack.clear();
            lastWheel = byWheel ? time : 0.0;
        }
        idle = now;
        idleSelection = getSelection ? getSelection() : 0;
        differ = ! idle.isEquivalentTo (other);
        rememberValues();
    }
    void step (std::vector<Snapshot>& from, std::vector<Snapshot>& to)
    {
        if (from.empty()) return;
        to.push_back ({ idle, other, slot, idleSelection });
        const auto s = from.back();
        from.pop_back();
        st->replaceState (s.state.createCopy());
        other = s.other;
        slot = s.slot;
        if (setSelection) setSelection (s.selection);
        settle();
    }
    // controls in the window announce a change with a gesture, automation does not
    void parameterValueChanged (int index, float value) override
    {
        if (gestures.load() > 0 && ! moved.load() && juce::MessageManager::existsAndIsCurrentThread()
            && (size_t) index < idleValues.size() && std::abs (value - idleValues[(size_t) index]) > 1.0e-6f) moved = true;
    }
    void parameterGestureChanged (int, bool starts) override { pending = true; gestures += starts ? 1 : -1; }

    juce::AudioProcessorValueTreeState* st = nullptr;
    juce::AudioProcessor* owner = nullptr;
    juce::ValueTree idle, other;           // the current settings after the last action, the settings of the other side
    int slot = 0;
    juce::uint32 idleSelection = 0;
    bool differ = false, wheel = false;
    double lastWheel = 0.0;
    std::atomic<bool> pending { false }, stale { false }, moved { false };
    std::vector<float> idleValues;
    std::atomic<int> gestures { 0 };
    std::vector<Snapshot> undoStack, redoStack;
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
    /** The same for the output of the console saturation (after its trim). */
    float takeDrivePeak (int ch) noexcept;
    float getAutoGainDB() const noexcept { return autoGainDB.load (std::memory_order_relaxed); }
    double getDisplaySampleRate() const noexcept { const auto r = getSampleRate(); return r > 0.0 ? r : 48000.0; }

    std::atomic<int> editorWidth { 1150 }, editorHeight { 690 };

    /** True while the host feeds the side-chain input. */
    bool isSidechainConnected() const noexcept { return scConnected.load (std::memory_order_relaxed); }

    /** Band audition (solo): -1 = off. */
    std::atomic<int> soloBand { -1 };

    /** Gain scale (1 = 100 %), applied to all band gains. */
    float getGainScale() const noexcept { return pGainScale->load() / 100.0f; }

    // ---- A/B compare (message thread) ----
    int getCurrentSlot() const noexcept { return undoManager.getSlot(); }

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
    std::atomic<float>* pDriveAmt = nullptr; std::atomic<float>* pDriveType = nullptr; std::atomic<float>* pDriveMix = nullptr; std::atomic<float>* pDriveTrim = nullptr;

    sq::ConsoleDrive drive;
    std::atomic<float>* pAnalogEq = nullptr;
    std::atomic<float>* pSatOrder = nullptr; std::atomic<float>* pSatQuality = nullptr;
    bool satFirst = true;
    int reportedLatency = 0;
    std::atomic<float>* pTsOn = nullptr;
    bool tsWasOn = false;

    // solo
    int lastSolo = -1;
    sq::BiquadCoeffs soloC[2];
    sq::BiquadState soloS[2][2];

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
    std::atomic<float> drivePeak[2] { { 0.0f }, { 0.0f } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StructQAudioProcessor)
};
