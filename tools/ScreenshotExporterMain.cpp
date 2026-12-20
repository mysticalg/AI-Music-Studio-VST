#include <JuceHeader.h>
#include <iostream>
#include <memory>
#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"

namespace
{
juce::File resolveOutputPath (int argc, char* argv[])
{
    if (argc < 2)
        return {};

    return juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[1]));
}

bool writePng (const juce::Image& image, const juce::File& outputFile)
{
    if (! image.isValid())
        return false;

    outputFile.getParentDirectory().createDirectory();

    if (outputFile.existsAsFile() && ! outputFile.deleteFile())
        return false;

    juce::FileOutputStream output (outputFile);

    if (! output.openedOk())
        return false;

    juce::PNGImageFormat pngFormat;
    return pngFormat.writeImageToStream (image, output);
}

bool choosePage (juce::Component& component, const juce::String& name)
{
    for (auto* child : component.getChildren())
    {
        if (! child->isVisible()) continue;
        if (auto* b = dynamic_cast<juce::Button*> (child); b && b->getName() == name && b->onClick)
        {
            b->onClick();
            return true;
        }
        if (choosePage (*child, name)) return true;
    }
    return false;
}
}

#include "SynthDisplayTests.h"
#include "ToneTests.h"

int main (int argc, char* argv[])
{
    const auto outputFile = resolveOutputPath (argc, argv);
    if (outputFile == juce::File())
    {
        std::cerr << "Usage: ScreenshotExporter <output-png-path> [program index [page]]\n"
                     "       ScreenshotExporter <output-dir> <program index> --check-displays\n";
        return 1;
    }

    juce::ScopedJuceInitialiser_GUI gui;

    AdvancedVSTiAudioProcessor processor;
    processor.setRateAndBufferSizeDetails (44100.0, 512);
    processor.prepareToPlay (44100.0, 512);
    if (argc >= 3)
    {
        const auto number = juce::String::fromUTF8 (argv[2]);
        const auto program = number.getIntValue();
        if (! number.containsOnly ("0123456789") || number.isEmpty()
            || ! juce::isPositiveAndBelow (program, processor.getNumPrograms()))
            return 4;
        processor.setCurrentProgram (program);
        // Program selection queues an AsyncUpdater. Capture on the message
        // thread to drain it before constructing the parameter attachments.
        juce::MemoryBlock snapshot;
        processor.getStateInformation (snapshot);
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        buffer.clear();
        processor.processBlock (buffer, midi);
        if (processor.getCurrentProgram() != program) return 5;
    }

    auto editor = std::unique_ptr<juce::AudioProcessorEditor> (processor.createEditor());
    if (editor == nullptr)
    {
        std::cerr << "Failed to create editor.\n";
        return 2;
    }

    editor->setVisible (true);
    editor->resized();
    if (argc >= 4 && juce::String::fromUTF8 (argv[3]) == "--check-displays")
        return checks::exercise (processor, *editor, outputFile) ? 0 : 7;
    if (argc >= 4 && juce::String::fromUTF8 (argv[3]) == "--check-percussion")
        return checks::percussion (processor, *editor, outputFile) ? 0 : 9;
    if (argc >= 4 && juce::String::fromUTF8 (argv[3]) == "--check-tones")
        return checks::tones (processor, *editor, outputFile) ? 0 : 8;
    if (argc >= 4 && ! choosePage (*editor, juce::String::fromUTF8 (argv[3])))
    {
        std::cerr << "Unknown editor page\n";
        return 6;
    }

    const auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    if (! writePng (snapshot, outputFile))
    {
        std::cerr << "Failed to write screenshot to " << outputFile.getFullPathName() << "\n";
        return 3;
    }

    std::cout << "Wrote screenshot to " << outputFile.getFullPathName() << "\n";
    return 0;
}
