#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace sq;

namespace
{
bool approxEqual (const LPSnapshot& a, const LPSnapshot& b) noexcept
{
    for (size_t i = 0; i < a.bands.size(); ++i)
    {
        const auto& x = a.bands[i];
        const auto& y = b.bands[i];
        if (x.engaged != y.engaged) return false;
        if (! x.engaged) continue;
        if (x.own != y.own || (x.own && (x.sens != y.sens || x.dur != y.dur))) return false;
        if (x.ch != y.ch || x.pl != y.pl || x.spec.type != y.spec.type || x.spec.slopeIndex != y.spec.slopeIndex) return false;
        if (std::abs (x.spec.freq - y.spec.freq) > y.spec.freq * 0.002) return false;
        if (std::abs (x.spec.gainDB - y.spec.gainDB) > 0.05) return false;
        if (std::abs (x.change - y.change) > 0.05 || std::abs (x.range - y.range) > 0.05) return false;
        if (std::abs (x.spec.q - y.spec.q) > y.spec.q * 0.005) return false;
    }
    return true;
}
}

StructQAudioProcessor::StructQAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "StructQ", createParameterLayout())
{
    undoManager.attach (apvts);
    for (int b = 0; b < kNumBands; ++b)
    {
        auto& p = bp[(size_t) b];
        p.active = apvts.getRawParameterValue (ID::band (b, "active"));
        p.bypass = apvts.getRawParameterValue (ID::band (b, "bypass"));
        p.freq   = apvts.getRawParameterValue (ID::band (b, "freq"));
        p.gain   = apvts.getRawParameterValue (ID::band (b, "gain"));
        p.q      = apvts.getRawParameterValue (ID::band (b, "q"));
        p.type   = apvts.getRawParameterValue (ID::band (b, "type"));
        p.slope  = apvts.getRawParameterValue (ID::band (b, "slope"));
        p.chan   = apvts.getRawParameterValue (ID::band (b, "chan"));
        p.place  = apvts.getRawParameterValue (ID::band (b, "place"));
        p.dyn    = apvts.getRawParameterValue (ID::band (b, "dyn"));
        p.thr    = apvts.getRawParameterValue (ID::band (b, "thr"));
        p.range  = apvts.getRawParameterValue (ID::band (b, "range"));
        p.sc     = apvts.getRawParameterValue (ID::band (b, "sc"));
        p.autoDyn = apvts.getRawParameterValue (ID::band (b, "auto"));
        p.below  = apvts.getRawParameterValue (ID::band (b, "below"));
        p.att    = apvts.getRawParameterValue (ID::band (b, "att"));
        p.rel    = apvts.getRawParameterValue (ID::band (b, "rel"));
        p.ratio  = apvts.getRawParameterValue (ID::band (b, "ratio"));
        p.knee   = apvts.getRawParameterValue (ID::band (b, "knee"));
        p.look   = apvts.getRawParameterValue (ID::band (b, "look"));
        p.amt    = apvts.getRawParameterValue (ID::band (b, "amt"));
        p.adur   = apvts.getRawParameterValue (ID::band (b, "adur"));
        p.sdur   = apvts.getRawParameterValue (ID::band (b, "sdur"));
        p.classic = apvts.getRawParameterValue (ID::band (b, "classic"));
    }

    pOut    = apvts.getRawParameterValue (ID::outGain);
    pAuto   = apvts.getRawParameterValue (ID::autoGain);
    pInv    = apvts.getRawParameterValue (ID::invert);
    pMode   = apvts.getRawParameterValue (ID::phaseMode);
    pSens   = apvts.getRawParameterValue (ID::tsSens);
    pSmooth = apvts.getRawParameterValue (ID::tsSmooth);
    pBal    = apvts.getRawParameterValue (ID::tsBalance);
    pGainScale = apvts.getRawParameterValue (ID::gainScale);
    pDriveAmt  = apvts.getRawParameterValue (ID::driveAmt);
    pDriveType = apvts.getRawParameterValue (ID::driveType);
    pDriveTrim = apvts.getRawParameterValue (ID::driveTrim);
    pDriveMix  = apvts.getRawParameterValue (ID::driveMix);
    pAnalogEq  = apvts.getRawParameterValue (ID::analogEq);
    pSatOrder  = apvts.getRawParameterValue (ID::satOrder);
    pSatQuality = apvts.getRawParameterValue (ID::satQuality);
    pTsOn      = apvts.getRawParameterValue (ID::tsOn);
}

StructQAudioProcessor::~StructQAudioProcessor() = default;

BandParams StructQAudioProcessor::getBandParams (int b) const noexcept
{
    const auto& p = bp[(size_t) b];
    BandParams r;
    r.active = p.active->load() > 0.5f;
    r.bypass = p.bypass->load() > 0.5f;
    r.type   = (FilterType) juce::jlimit (0, kNumTypes - 1, juce::roundToInt (p.type->load()));
    r.freq   = p.freq->load();
    r.gain   = p.gain->load();
    r.q      = p.q->load();
    r.slope  = juce::jlimit (0, kNumSlopes - 1, juce::roundToInt (p.slope->load()));
    r.ch     = (ChannelRoute) juce::jlimit (0, 4, juce::roundToInt (p.chan->load()));
    r.pl     = (Placement) juce::jlimit (0, 2, juce::roundToInt (p.place->load()));
    r.dyn    = p.dyn->load() > 0.5f;
    r.thr    = p.thr->load();
    r.range  = p.range->load();
    r.sc     = p.sc->load() > 0.5f;
    r.autoDyn = p.autoDyn->load() > 0.5f;
    r.below  = p.below->load() > 0.5f;
    r.att    = p.att->load();
    r.rel    = p.rel->load();
    r.ratio  = p.ratio->load();
    r.knee   = p.knee->load();
    r.look   = p.look->load();
    r.sens   = p.amt->load();
    r.dur    = (r.pl == Placement::Sustain ? p.sdur : p.adur)->load();
    r.classic = p.classic->load() > 0.5f;
    return r;
}

void StructQAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate;
    chunkCap = juce::jlimit (64, 8192, samplesPerBlock > 0 ? samplesPerBlock : 512);

    work.setSize (10, chunkCap, false, true, false);
    onset.setSize (1, chunkCap, false, true, false);
    masks.setSize (kNumBands, chunkCap, false, true, false);
    lookMax = juce::roundToInt (fs * 0.02);
    history.setSize (4, lookMax + chunkCap, false, true, false);
    lookOn = needsLookahead();
    lookMix = lookOn ? 1.0f : 0.0f;
    historyLen = historyFill = 0;
    for (auto& m : hitMasks) m.reset();
    splitter.prepare (fs);
    drive.prepare (fs, chunkCap);
    satFirst = pSatOrder->load() < 0.5f;
    lastSolo = -1;
    for (auto& b : bands) b.prepare (fs);
    lpEngine.prepare (fs, chunkCap);

    outGainSm.reset (fs, 0.05);
    gTSm.reset (fs, 0.03);
    gSSm.reset (fs, 0.03);
    outGainSm.setCurrentAndTargetValue (1.0f);
    gTSm.setCurrentAndTargetValue (1.0f);
    gSSm.setCurrentAndTargetValue (1.0f);

    for (int b = 0; b < kNumBands; ++b)
    {
        lastParams[(size_t) b] = getBandParams (b);
        lastParams[(size_t) b].gain *= pGainScale->load() / 100.0f;
        bands[(size_t) b].setTarget (lastParams[(size_t) b]);
    }
    updateAutoGain();

    lastMode = juce::roundToInt (pMode->load());
    snapshotValid = false;
    drive.setParameters ((DriveModel) juce::jlimit (0, 2, juce::roundToInt (pDriveType->load())), pAnalogEq->load() > 0.5f,
                         pDriveAmt->load(), pDriveTrim->load(), pDriveMix->load() / 100.0f, juce::roundToInt (pSatQuality->load()));
    reportedLatency = (lastMode == 1 ? lpEngine.getLatencySamples() : 0) + drive.getLatencySamples() + (lookOn ? lookMax : 0);
    setLatencySamples (reportedLatency);
}

void StructQAudioProcessor::releaseResources()
{
    resetDSP();
}

bool StructQAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != out)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void StructQAudioProcessor::updateAutoGain() noexcept
{
    constexpr int P = 48;
    double sum = 0.0;

    for (const auto& p : lastParams)
    {
        if (! p.active || p.bypass || ! typeHasGain (p.type))
            continue;

        const double weight = (p.ch == ChannelRoute::Stereo ? 1.0 : 0.5) * (p.pl == Placement::All ? 1.0 : 0.5);
        const SectionSet ss = FilterDesign::design (toSpec (p), fs);

        for (int k = 0; k < P; ++k)
        {
            const double f = 20.0 * std::pow (1000.0, (double) k / (double) (P - 1));
            if (f >= fs * 0.5) break;
            sum += weight * 20.0 * std::log10 (std::max (1.0e-6, ss.magnitude (f, fs)));
        }
    }

    autoGainDB.store ((float) juce::jlimit (-24.0, 24.0, -sum / (double) P));
}

void StructQAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn  = getMainBusNumInputChannels();
    const int numOut = getMainBusNumOutputChannels();
    const int n = buffer.getNumSamples();

    for (int c = numIn; c < numOut; ++c)
        buffer.clear (c, 0, n);

    // external side-chain
    const float* scL = nullptr;
    const float* scR = nullptr;
    if (getBusCount (true) > 1)
    {
        auto* scBus = getBus (true, 1);
        if (scBus != nullptr && scBus->isEnabled() && scBus->getNumberOfChannels() > 0)
        {
            auto scBuf = getBusBuffer (buffer, true, 1);
            if (scBuf.getNumChannels() > 0)
            {
                scL = scBuf.getReadPointer (0);
                scR = scBuf.getNumChannels() > 1 ? scBuf.getReadPointer (1) : scL;
            }
        }
    }
    scConnected.store (scL != nullptr, std::memory_order_relaxed);

    if (numIn == 0 || n == 0)
        return;
    hostBlock.store (n, std::memory_order_relaxed);

    // ---- phase mode ----
    const int mode = juce::roundToInt (pMode->load());
    if (mode != lastMode)
    {
        for (auto& b : bands) b.reset();
        lpEngine.reset();
        lastMode = mode;
        snapshotValid = false;
    }

    // ---- band parameters ----
    bool changed = false, look = false;
    // The one split for the whole plugin (its switch, sensitivity, smoothing and balance are not shown any more)
    // is there for bands of older sessions; new bands have a split of their own.
    const bool tsOn = pTsOn->load() > 0.5f;
    if (tsOn != tsWasOn) { splitter.reset(); tsWasOn = tsOn; }
    const float gainScale = pGainScale->load() / 100.0f;
    for (int b = 0; b < kNumBands; ++b)
    {
        if (! lastParams[(size_t) b].active && bp[(size_t) b].active->load() <= 0.5f) continue;     // still off
        auto p = getBandParams (b);
        if (! tsOn && p.classic) p.pl = Placement::All;
        p.gain *= gainScale;
        p.range *= gainScale;
        if (p != lastParams[(size_t) b])
        {
            lastParams[(size_t) b] = p;
            changed = true;
        }
        bands[(size_t) b].setTarget (p);
        look = look || (p.active && ! p.bypass && p.usesLookahead());
    }
    if (changed)
        updateAutoGain();

    splitter.setParameters (pSens->load() / 100.0f, pSmooth->load());
    // console saturation (one reference Buss mode per desk), only with Analog EQ on.
    // Drive 0 = the desk's own colour, off = purely digital EQ (the stage is bypassed exactly).
    const auto model = (DriveModel) juce::jlimit (0, 2, juce::roundToInt (pDriveType->load()));
    // Changing the order fades the stage out, moves it, and fades it back in.
    const bool wantFirst = pSatOrder->load() < 0.5f;
    if (wantFirst != satFirst && drive.isIdle()) satFirst = wantFirst;
    drive.setParameters (model, pAnalogEq->load() > 0.5f && wantFirst == satFirst,
                         pDriveAmt->load(), pDriveTrim->load(), pDriveMix->load() / 100.0f, juce::roundToInt (pSatQuality->load()));

    lookOn = look;
    const int latency = (mode == 1 ? lpEngine.getLatencySamples() : 0) + drive.getLatencySamples() + (lookOn ? lookMax : 0);
    if (latency != reportedLatency) { reportedLatency = latency; setLatencySamples (latency); }

    const float bal = tsOn ? juce::jlimit (-1.0f, 1.0f, pBal->load() / 100.0f) : 0.0f;
    gTSm.setTargetValue (bal < 0.0f ? 1.0f + bal : 1.0f);
    gSSm.setTargetValue (bal > 0.0f ? 1.0f - bal : 1.0f);

    const float outDB = pOut->load() + (pAuto->load() > 0.5f ? autoGainDB.load() : 0.0f);
    const float sign = pInv->load() > 0.5f ? -1.0f : 1.0f;
    outGainSm.setTargetValue (juce::Decibels::decibelsToGain (outDB) * sign);

    float* L = buffer.getWritePointer (0);
    float* R = numIn > 1 ? buffer.getWritePointer (1) : nullptr;

    // safety watchdog (input level before processing)
    float inPeak = buffer.getMagnitude (0, 0, n);
    if (R != nullptr) inPeak = juce::jmax (inPeak, buffer.getMagnitude (1, 0, n));

    for (int off = 0; off < n; off += chunkCap)
    {
        const int len = juce::jmin (chunkCap, n - off);
        float* r = nullptr;
        if (R != nullptr)
            r = R + off;
        else
        {
            r = work.getWritePointer (4);
            juce::FloatVectorOperations::copy (r, L + off, len);
        }
        processChunk (L + off, r, scL != nullptr ? scL + off : nullptr, scR != nullptr ? scR + off : nullptr, len);
    }

    // ---- safety: the plugin must never make sound on its own ----
    // 1) any NaN/Inf in the output -> silence the block and reset every DSP state
    // 2) input silent for > 2 s but output still not silent -> something is self-sustaining: reset
    float outPeak = 0.0f;
    bool bad = false;
    for (int c = 0; c < juce::jmin (2, numOut); ++c)
    {
        const float* d = buffer.getReadPointer (c);
        for (int i = 0; i < n; ++i)
        {
            const float v = d[i];
            if (! std::isfinite (v)) { bad = true; break; }
            outPeak = juce::jmax (outPeak, std::abs (v));
        }
    }
    silentInSamples = inPeak < 1.0e-7f ? silentInSamples + n : 0;
    if (bad || (silentInSamples > (juce::int64) (fs * 2.0) && outPeak > 1.0e-6f))
    {
        resetDSP();
        for (int c = 0; c < numOut; ++c)
            buffer.clear (c, 0, n);
    }
}

void StructQAudioProcessor::advanceShown (double seconds) noexcept
{
    const auto end = (double) trailEnd.load (std::memory_order_acquire) - 129.0;       // the last full step
    const double block = hostBlock.load (std::memory_order_relaxed);
    const double rate = getDisplaySampleRate(), off = end - 0.75 * block - 256.0 - shownSample;
    // it keeps its own even pace and is led only softly; without new sound it runs up to the last step
    if (std::abs (off) > 0.3 * rate) shownSample = end;
    else shownSample += seconds * rate + off * juce::jmin (1.0, seconds / 0.25);
    shownSample = juce::jlimit (juce::jmax (0.0, end - 250.0 * 128.0), juce::jmax (0.0, end), shownSample);
}

void StructQAudioProcessor::resetDSP()
{
    for (auto& b : bands) b.reset();
    lpEngine.reset();
    splitter.reset();
    for (auto& m : hitMasks) m.reset();
    history.clear();
    drive.reset();
}

bool StructQAudioProcessor::needsLookahead() const noexcept
{
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto p = getBandParams (b);
        if (p.active && ! p.bypass && p.usesLookahead()) return true;
    }
    return false;
}

void StructQAudioProcessor::reset()
{
    resetDSP();
    silentInSamples = 0;
}

void StructQAudioProcessor::processChunk (float* L, float* R, const float* scL, const float* scR, int n) noexcept
{
    float* tL = work.getWritePointer (0);
    float* tR = work.getWritePointer (1);
    float* sL = work.getWritePointer (2);
    float* sR = work.getWritePointer (3);

    // pre-EQ analyzer
    preFifo.push (L, R, n);
    if (scL != nullptr) scFifo.push (scL, scR, n);

    if (satFirst) drive.process (L, R, n);   // console saturation in front of the EQ (off = digital)

    // lookahead: the signal waits 20 ms, the detectors hear it earlier
    // (nothing to do while no band uses it; it starts from silence and fades in once the 20 ms are there)
    if (! lookOn && lookMix <= 0.0f) historyFill = 0;
    else for (int c = 0; c < 4; ++c)
    {
        if (c == 0 && historyFill == 0) { history.clear(); historyLen = n; }
        const float* in[] = { L, R, scL, scR };
        float* h = history.getWritePointer (c);
        std::memmove (h, h + historyLen, sizeof (float) * (size_t) lookMax);
        if (in[c] != nullptr) juce::FloatVectorOperations::copy (h + lookMax, in[c], n);
        else                  juce::FloatVectorOperations::clear (h + lookMax, n);
    }
    historyLen = n;
    if (lookOn || lookMix > 0.0f)
    {
        const float* dL = history.getReadPointer (0);
        const float* dR = history.getReadPointer (1);
        const float inc = lookOn && historyFill < lookMax ? 0.0f : (lookOn ? 1.0f : -1.0f) / (float) (0.01 * fs);
        historyFill = juce::jmin (lookMax, historyFill + n);
        for (int i = 0; i < n; ++i)
        {
            lookMix = juce::jlimit (0.0f, 1.0f, lookMix + inc);
            L[i] = lookMix >= 1.0f ? dL[i] : L[i] + lookMix * (dL[i] - L[i]);
            R[i] = lookMix >= 1.0f ? dR[i] : R[i] + lookMix * (dR[i] - R[i]);
        }
    }

    // where the hits are, and the part each T/S band takes
    if (tsWasOn) splitter.detect (L, R, onset.getWritePointer (0), n);
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto& p = lastParams[(size_t) b];
        auto& m = hitMasks[(size_t) b];
        if (! (p.active && ! p.bypass && p.ownSplit())) { if (hadMask[(size_t) b]) m.reset(); hadMask[(size_t) b] = false; continue; }
        hadMask[(size_t) b] = true;
        m.setParameters (fs, p.pl == Placement::Sustain, p.sens * 0.01f, p.dur, typeHasGain (p.type) ? p.gain : -24.0f);
        m.process (L, R, masks.getWritePointer (b), n);
    }

    // the split of older sessions (transient + sustain == input); off = whole signal in one stream
    if (tsWasOn)
    {
        splitter.process (L, R, onset.getReadPointer (0), tL, tR, sL, sR, n);
    }
    else
    {
        juce::FloatVectorOperations::copy (tL, L, n);
        juce::FloatVectorOperations::copy (tR, R, n);
        juce::FloatVectorOperations::clear (sL, n);
        juce::FloatVectorOperations::clear (sR, n);
    }

    // T/S balance
    if (gTSm.isSmoothing() || gSSm.isSmoothing() || gTSm.getTargetValue() != 1.0f || gSSm.getTargetValue() != 1.0f)
    {
        for (int i = 0; i < n; ++i)
        {
            const float gt = gTSm.getNextValue();
            const float gs = gSSm.getNextValue();
            tL[i] *= gt; tR[i] *= gt;
            sL[i] *= gs; sR[i] *= gs;
        }
    }

    const bool linear = lastMode == 1;

    const int solo = soloBand.load (std::memory_order_relaxed);
    const bool soloOn = solo >= 0 && solo < kNumBands && lastParams[(size_t) solo].active;
    if (soloOn)
        for (int c = 0; c < 4; ++c)
            juce::FloatVectorOperations::copy (work.getWritePointer (6 + c), work.getReadPointer (c), n);

    constexpr int kSub = 32;
    auto end = trailEnd.load (std::memory_order_relaxed);
    for (int off = 0; off < n; off += kSub)
    {
        const int len = juce::jmin (kSub, n - off);
        for (int k = 0; k < kNumBands; ++k)
        {
            const auto& p = lastParams[(size_t) k];
            if (off > 0 && (! p.active || p.bypass)) continue;      // off: told once
            const bool early = lookOn && p.usesLookahead();
            const int shift = off + (early ? juce::jlimit (0, lookMax, juce::roundToInt (p.look * 0.001 * fs)) : 0);
            const auto past = [&] (int c) { return history.getReadPointer (c) + shift; };
            const float* sideL = scL == nullptr ? nullptr : lookOn ? past (2) : scL + off;
            const float* sideR = scR == nullptr ? nullptr : lookOn ? past (3) : scR + off;
            bands[(size_t) k].process (tL + off, tR + off, sL + off, sR + off, len, ! linear, tsWasOn, sideL, sideR,
                                       hadMask[(size_t) k] ? masks.getReadPointer (k) + off : nullptr,
                                       early ? past (0) : nullptr, early ? past (1) : nullptr);
        }
        auto& step = trail[trailSlot ((double) end)];
        const bool full = (end + len) / 128 != end / 128;
        end += len;
        for (size_t k = 0; full && k < (size_t) kNumBands; ++k)
        {
            step[k].gain.store (bands[k].getDynamicGainOffset(), std::memory_order_relaxed);
            step[k].level.store (bands[k].getLevel(), std::memory_order_relaxed);
        }
    }
    trailEnd.store (end, std::memory_order_release);

    if (! linear)
    {
        for (int i = 0; i < n; ++i)
        {
            L[i] = tL[i] + sL[i];
            R[i] = tR[i] + sR[i];
        }
    }
    else
    {
        LPSnapshot snap;
        for (int b = 0; b < kNumBands; ++b)
            snap.bands[(size_t) b] = bands[(size_t) b].getLPSpec();

        const bool offline = isNonRealtime();
        if (! snapshotValid || ! approxEqual (snap, lastSnapshot))
        {
            settling = juce::roundToInt (0.15 * fs);
            const bool first = ! snapshotValid;
            if (lpEngine.submit (snap))
            {
                lastSnapshot = snap;
                snapshotValid = true;
                if (offline && first) juce::Thread::sleep (40);
            }
        }

        lpEngine.process (tL, tR, sL, sR, masks, L, R, n);

        // A bounce runs faster than the filters are worked out: while they move it waits, so that it sounds like playback
        if (settling > 0)
        {
            settling -= n;
            offlineWait += offline ? 1000.0 * n / fs : 0.0;
            if (const int ms = (int) offlineWait; ms > 0) { juce::Thread::sleep (ms); offlineWait -= ms; }
        }
    }

    if (soloOn)
        processSolo (L, R, n);
    else
    {
        if (lastSolo != -1) lastSolo = -1;
        if (! satFirst) drive.process (L, R, n);
    }

    // output gain / auto gain / phase invert
    for (int i = 0; i < n; ++i)
    {
        const float g = outGainSm.getNextValue();
        L[i] *= g;
        R[i] *= g;
    }

    for (int c = 0; c < 2; ++c)   // the desk's own meter: straight after the saturation
        if (drive.getPeak (c) > drivePeak[c].load (std::memory_order_relaxed)) drivePeak[c].store (drive.getPeak (c), std::memory_order_relaxed);

    float pl = 0.0f, pr = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        pl = juce::jmax (pl, std::abs (L[i]));
        pr = juce::jmax (pr, std::abs (R[i]));
    }
    postFifo.push (L, R, n);
    if (pl > outPeakL.load (std::memory_order_relaxed)) outPeakL.store (pl, std::memory_order_relaxed);
    if (pr > outPeakR.load (std::memory_order_relaxed)) outPeakR.store (pr, std::memory_order_relaxed);
}

void StructQAudioProcessor::processSolo (float* L, float* R, int n) noexcept
{
    const int b = soloBand.load (std::memory_order_relaxed);
    const auto& p = lastParams[(size_t) b];

    if (b != lastSolo)
    {
        for (auto& chs : soloS) for (auto& s : chs) s.reset();
        lastSolo = b;
    }

    // audition filter: band-pass around the band, or what a cut removes
    FilterType detType = FilterType::Bell;
    switch (p.type)
    {
        case FilterType::LowShelf:  detType = FilterType::LowShelf;  break;
        case FilterType::HighShelf: detType = FilterType::HighShelf; break;
        case FilterType::LowCut:    detType = FilterType::LowShelf;  break; // hear the removed lows
        case FilterType::HighCut:   detType = FilterType::HighShelf; break; // hear the removed highs
        default: break;
    }
    soloC[0] = FilterDesign::detectorCoeffs (detType, p.freq, juce::jmax (0.3f, p.q), fs);
    soloC[1] = soloC[0];

    const float* tL = work.getReadPointer (6);
    const float* tR = work.getReadPointer (7);
    const float* sL = work.getReadPointer (8);
    const float* sR = work.getReadPointer (9);
    const float* mask = p.ownSplit() ? masks.getReadPointer (b) : nullptr;

    for (int i = 0; i < n; ++i)
    {
        double l, r;
        if (mask != nullptr) { l = (tL[i] + sL[i]) * mask[i]; r = (tR[i] + sR[i]) * mask[i]; }
        else switch (p.pl)
        {
            case Placement::Transient: l = tL[i]; r = tR[i]; break;
            case Placement::Sustain:   l = sL[i]; r = sR[i]; break;
            default:                   l = tL[i] + sL[i]; r = tR[i] + sR[i]; break;
        }

        switch (p.ch)
        {
            case ChannelRoute::Left:  r = l; break;
            case ChannelRoute::Right: l = r; break;
            case ChannelRoute::Mid:   l = r = 0.5 * (l + r); break;
            case ChannelRoute::Side:  { const double s = 0.5 * (l - r); l = s; r = -s; break; }
            default: break;
        }

        for (int k = 0; k < 2; ++k)
        {
            l = soloS[0][k].process (l, soloC[k]);
            r = soloS[1][k].process (r, soloC[k]);
        }
        L[i] = (float) l;
        R[i] = (float) r;
    }
}

void StructQAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("uiW", editorWidth.load(), nullptr);
    state.setProperty ("uiH", editorHeight.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

/** Sessions from before the band compressor and the T/S settings of each band: the bands keep their sound,
    and their new controls start where they come closest to it. */
static void keepOldBands (juce::ValueTree& tree)
{
    if (tree.getChildWithProperty ("id", ID::band (0, "classic")).isValid()) return;
    const auto value = [&tree] (const juce::String& id, double missing)
    {
        const auto c = tree.getChildWithProperty ("id", id);
        return c.isValid() ? (double) c.getProperty ("value", missing) : missing;
    };
    const auto put = [&tree] (const juce::String& id, double v)
    {
        auto c = tree.getChildWithProperty ("id", id);
        if (! c.isValid()) { c = juce::ValueTree ("PARAM"); c.setProperty ("id", id, nullptr); tree.appendChild (c, nullptr); }
        c.setProperty ("value", v, nullptr);
    };
    const bool split = value (ID::tsOn, 0) > 0.5;
    const double sens = value (ID::tsSens, 50), smooth = value (ID::tsSmooth, 60);
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto id = [b] (const char* name) { return ID::band (b, name); };
        if (! split) put (id ("place"), 0);
        const int place = juce::roundToInt (value (id ("place"), 0));
        const bool dyn = value (id ("dyn"), 0) > 0.5;
        put (id ("classic"), value (id ("active"), 0) > 0.5 && (dyn || place != 0) ? 1 : 0);
        put (id ("auto"), dyn ? 0 : 1);
        put (id ("below"), 0);
        put (id ("att"), dyn ? 30 : 35);
        put (id ("rel"), dyn ? 0 : 50);
        put (id ("ratio"), dyn ? 1.0 / (1.0 - juce::jlimit (0.0, 0.99, std::abs (value (id ("range"), -6)) / 12.0)) : 100);
        put (id ("knee"), dyn ? 0 : 12);
        put (id ("look"), 0);
        put (id ("amt"), place == 2 ? 100.0 - sens : place == 1 ? sens : 50);
        put (id ("adur"), place == 1 ? smooth : 60);
        put (id ("sdur"), place == 2 ? 1000 : 300);
    }
}

void StructQAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            editorWidth.store ((int) tree.getProperty ("uiW", 1150));
            editorHeight.store ((int) tree.getProperty ("uiH", 690));
            // older sessions without the T/S switch: turn it on if any band used T/S placement
            if (! tree.getChildWithProperty ("id", ID::tsOn).isValid())
            {
                bool used = false;
                for (int b = 0; b < kNumBands && ! used; ++b)
                {
                    auto c = tree.getChildWithProperty ("id", ID::band (b, "place"));
                    auto a = tree.getChildWithProperty ("id", ID::band (b, "active"));
                    used = c.isValid() && a.isValid() && (double) a.getProperty ("value") > 0.5 && (double) c.getProperty ("value") > 0.5;
                }
                juce::ValueTree t ("PARAM");
                t.setProperty ("id", ID::tsOn, nullptr);
                t.setProperty ("value", used ? 1.0 : 0.0, nullptr);
                tree.appendChild (t, nullptr);
            }
            // sessions from before the oversampling setting keep their sound
            if (! tree.getChildWithProperty ("id", ID::satQuality).isValid())
            {
                juce::ValueTree t ("PARAM");
                t.setProperty ("id", ID::satQuality, nullptr);
                t.setProperty ("value", 1.0, nullptr);
                tree.appendChild (t, nullptr);
            }
            keepOldBands (tree);
            apvts.replaceState (tree);
            undoManager.clearUndoHistory();
        }
    }
}

float StructQAudioProcessor::takeDrivePeak (int ch) noexcept { return drivePeak[ch].exchange (0.0f); }

float StructQAudioProcessor::takeOutputPeak (int ch) noexcept
{
    return (ch == 0 ? outPeakL : outPeakR).exchange (0.0f);
}

juce::AudioProcessorEditor* StructQAudioProcessor::createEditor()
{
    return new StructQAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new StructQAudioProcessor();
}
