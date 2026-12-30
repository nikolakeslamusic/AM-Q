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
        if (x.ch != y.ch || x.pl != y.pl || x.spec.type != y.spec.type || x.spec.slopeIndex != y.spec.slopeIndex) return false;
        if (std::abs (x.spec.freq - y.spec.freq) > y.spec.freq * 0.002) return false;
        if (std::abs (x.spec.gainDB - y.spec.gainDB) > 0.05) return false;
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
    return r;
}

void StructQAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate;
    chunkCap = juce::jlimit (64, 8192, samplesPerBlock > 0 ? samplesPerBlock : 512);

    work.setSize (10, chunkCap, false, true, false);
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
    }
    updateAutoGain();

    lastMode = juce::roundToInt (pMode->load());
    snapshotValid = false;
    drive.setParameters ((DriveModel) juce::jlimit (0, 2, juce::roundToInt (pDriveType->load())), pAnalogEq->load() > 0.5f,
                         pDriveAmt->load(), pDriveTrim->load(), pDriveMix->load() / 100.0f, juce::roundToInt (pSatQuality->load()));
    reportedLatency = (lastMode == 1 ? lpEngine.getLatencySamples() : 0) + drive.getLatencySamples();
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
    bool changed = false;
    const bool tsOn = pTsOn->load() > 0.5f;
    if (tsOn != tsWasOn) { splitter.reset(); tsWasOn = tsOn; }
    const float gainScale = pGainScale->load() / 100.0f;
    for (int b = 0; b < kNumBands; ++b)
    {
        auto p = getBandParams (b);
        if (! tsOn) p.pl = Placement::All;   // T/S split off: every band sees the whole signal
        p.gain *= gainScale;
        p.range *= gainScale;
        if (p != lastParams[(size_t) b])
        {
            lastParams[(size_t) b] = p;
            changed = true;
        }
        bands[(size_t) b].setTarget (p);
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

    const int latency = (mode == 1 ? lpEngine.getLatencySamples() : 0) + drive.getLatencySamples();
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

void StructQAudioProcessor::resetDSP()
{
    for (auto& b : bands) b.reset();
    lpEngine.reset();
    splitter.reset();
    drive.reset();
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
    float* scr = work.getWritePointer (5);

    // pre-EQ analyzer
    preFifo.push (L, R, n);
    if (scL != nullptr) scFifo.push (scL, scR, n);

    if (satFirst) drive.process (L, R, n);   // console saturation in front of the EQ (off = digital)

    // T/S split (transient + sustain == input); off = whole signal in one stream
    if (tsWasOn)
    {
        splitter.process (L, R, tL, tR, sL, sR, n);
        tsActivity.store (splitter.getMask(), std::memory_order_relaxed);
    }
    else
    {
        juce::FloatVectorOperations::copy (tL, L, n);
        juce::FloatVectorOperations::copy (tR, R, n);
        juce::FloatVectorOperations::clear (sL, n);
        juce::FloatVectorOperations::clear (sR, n);
        tsActivity.store (0.0f, std::memory_order_relaxed);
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
    for (int off = 0; off < n; off += kSub)
    {
        const int len = juce::jmin (kSub, n - off);
        for (auto& b : bands)
            b.process (tL + off, tR + off, sL + off, sR + off, len, ! linear, tsWasOn,
                       scL != nullptr ? scL + off : nullptr, scR != nullptr ? scR + off : nullptr);
    }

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

        if (! snapshotValid || ! approxEqual (snap, lastSnapshot))
        {
            if (lpEngine.submit (snap))
            {
                lastSnapshot = snap;
                snapshotValid = true;
            }
        }

        lpEngine.process (tL, tR, sL, sR, L, R, n);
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

    for (int i = 0; i < n; ++i)
    {
        double l, r;
        switch (p.pl)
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
