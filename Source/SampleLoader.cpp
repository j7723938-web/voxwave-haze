#include "SampleLoader.h"

#include "DSP/Common.h"

SampleLoader::SampleLoader (SampleSlot& s) : slot (s) {}

SampleLoader::~SampleLoader()
{
    ++generation;
    pool.removeAllJobs (true, 10000);
}

juce::File SampleLoader::getDirectory()
{
    auto directory = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);

   #if JUCE_MAC
    directory = directory.getChildFile ("Application Support");
   #endif

    return directory.getChildFile ("VoxWave").getChildFile ("Haze").getChildFile ("Samples");
}

bool SampleLoader::isSupported (const juce::String& path)
{
    return juce::File::createFileWithoutCheckingPath (path).hasFileExtension ("wav;aif;aiff;flac;mp3");
}

juce::String SampleLoader::getFileName() const
{
    const juce::ScopedLock lock (nameLock);
    return name;
}

void SampleLoader::setFileName (const juce::String& newName)
{
    const juce::ScopedLock lock (nameLock);
    name = newName;
}

void SampleLoader::import (const juce::File& file)
{
    setFileName (file.getFileName());
    start (file, true);
}

void SampleLoader::restore (const juce::String& fileName)
{
    // Only ever a plain name inside the sample folder, whatever a session or preset file says
    const auto plain = fileName.isEmpty() ? juce::String() : juce::File::createLegalFileName (fileName);

    if (plain == getFileName() && (plain.isEmpty() || getStatus() == Status::ready || getStatus() == Status::loading))
        return;

    setFileName (plain);

    if (plain.isEmpty())
    {
        ++generation;
        status = Status::none;
        slot.publish (std::make_unique<TextureSample>());
        return;
    }

    start (getDirectory().getChildFile (plain), false);
}

void SampleLoader::start (const juce::File& file, bool copyFirst)
{
    const auto job = ++generation;
    status = Status::loading;

    pool.addJob ([this, file, copyFirst, job]
    {
        auto result = Status::ready;
        std::unique_ptr<TextureSample> sample;
        auto source = file;

        if (! file.existsAsFile())
        {
            result = Status::missing;
        }
        else
        {
            sample = decode (file); // before copying, so that unreadable files never end up in the folder
            if (sample == nullptr)
                result = Status::unreadable;
            else if (copyFirst)
                source = copyIntoLibrary (file);

            if (source == juce::File())
            {
                source = file;
                sample = nullptr;
                result = Status::unreadable;
            }
        }

        if (generation.load() != job)
            return; // something newer has been requested meanwhile

        if (sample == nullptr)
            sample = std::make_unique<TextureSample>(); // stays silent

        setFileName (source.getFileName());
        slot.publish (std::move (sample));
        status = result;
    });
}

juce::File SampleLoader::copyIntoLibrary (const juce::File& file)
{
    const auto directory = getDirectory();

    if (file.isAChildOf (directory))
        return file;

    if (! directory.createDirectory())
        return {};

    auto target = directory.getChildFile (juce::File::createLegalFileName (file.getFileName()));

    // Never replace a different sample that happens to have the same name
    if (target.existsAsFile() && ! target.hasIdenticalContentTo (file))
        target = target.getNonexistentSibling();

    return target.existsAsFile() || file.copyFileTo (target) ? target : juce::File();
}

std::unique_ptr<TextureSample> SampleLoader::decode (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr || reader->sampleRate < 1000.0 || reader->sampleRate > 800000.0
        || reader->numChannels == 0 || reader->lengthInSamples < 64)
        return nullptr;

    const auto length = (int) std::min (reader->lengthInSamples, (juce::int64) (maxSeconds * reader->sampleRate));
    auto sample = std::make_unique<TextureSample>();
    sample->sampleRate = reader->sampleRate;
    sample->audio.setSize (2, length);

    if (! reader->read (&sample->audio, 0, length, 0, true, true))
        return nullptr;

    // Broken files may contain anything
    auto* const* channels = sample->audio.getArrayOfWritePointers();
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < length; ++i)
            if (! std::isfinite (channels[ch][i]))
                channels[ch][i] = 0.0f;

    // Bring it to the engine's nominal loudness; quiet passages do not count
    haze::KWeighting4 weighting;
    weighting.prepare (sample->sampleRate);
    const auto block = juce::jmax (1, (int) (sample->sampleRate * 0.1));
    std::vector<double> powers;
    alignas (16) float lanes[4] {};
    double sum = 0.0, loudest = 0.0;

    for (int i = 0; i < length; ++i)
    {
        lanes[0] = channels[0][i];
        lanes[1] = channels[1][i];
        lanes[2] = lanes[3] = 0.0f;
        weighting.process (haze::KWeighting4::Vec::fromRawArray (lanes)).copyToRawArray (lanes);
        sum += 0.5 * ((double) lanes[0] * lanes[0] + (double) lanes[1] * lanes[1]);

        if ((i + 1) % block == 0 || i + 1 == length)
        {
            powers.push_back (sum / (i % block + 1));
            loudest = std::max (loudest, powers.back());
            sum = 0.0;
        }
    }

    double mean = 0.0;
    int count = 0;
    for (const auto p : powers)
        if (p > loudest * 0.01)
        {
            mean += p;
            ++count;
        }

    if (count > 0 && mean > 0.0)
        sample->audio.applyGain ((float) juce::jlimit (0.01, 100.0, haze::nominalLevel / std::sqrt (mean / count)));

    return sample;
}

bool SampleLoader::waitUntilIdle (int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;
    while (pool.getNumJobs() > 0)
    {
        if (juce::Time::getMillisecondCounter() > end)
            return false;
        juce::Thread::sleep (2);
    }
    return true;
}
