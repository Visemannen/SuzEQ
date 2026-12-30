# Local Windows VST3 integration. Keep installed JUCE and Standalone untouched.
function(suzeq_vst3_view)
    set(target juce_audio_plugin_client_VST3)
    get_target_property(sources ${target} INTERFACE_SOURCES)
    set(original "${SUZEQ_JUCE}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
    file(SHA256 "${original}" digest)
    if(NOT digest STREQUAL "16031325b31be2e32b23689f07338bd6c631941475b9bbf87d176d1f2565c202")
        message(FATAL_ERROR "Review the SuzEQ view and automation integration before changing JUCE 8.0.12")
    endif()
    file(READ "${original}" code)
    # Snapshot recalls update the controller as usual. Notify the host once
    # via kParamValuesChanged, not via a series of unpaired performEdit calls.
    string(REPLACE "performEdit (vstParamId, newValue);"
        "if (SuzEQ::snapshotRecall != getPluginInstance()) performEdit (vstParamId, newValue);" code "${code}")
    string(REPLACE "flags |= pluginShouldBeMarkedDirtyFlag;"
        "{ flags |= pluginShouldBeMarkedDirtyFlag;
              if (SuzEQ::snapshotRecall != nullptr && SuzEQ::snapshotRecall == getPluginInstance())
                  flags |= Vst::kParamValuesChanged; }" code "${code}")
    string(REPLACE "#include <juce_audio_plugin_client/VST3/juce_VST3ModuleInfo.h>"
        "#include <juce_audio_plugin_client/VST3/juce_VST3ModuleInfo.h>\n#include <ui/EditorView.h>\n#include <HostInput.h>\n#include <SatQueue.h>" code "${code}")
    # Keep JUCE's final parameter value for the controller. Also pass the
    # borrowed PRE/POST points and prior value into the audio call.
    string(REPLACE "void processParameterChanges (Vst::IParameterChanges& paramChanges)"
        "void processParameterChanges (Vst::IParameterChanges& paramChanges, SuzEQ::SatQueue& satQueue)" code "${code}")
    string(REPLACE "if (data.inputParameterChanges != nullptr)"
        "SuzEQ::SatQueue satQueue;\n        if (data.inputParameterChanges != nullptr)" code "${code}")
    string(REPLACE "setValueAndNotifyIfChanged (*param, (float) change->value);"
        "{ if (vstParamID == SuzEQ::SatQueue::id) satQueue.bind (paramQueue, param->getValue() >= 0.5f);
                          setValueAndNotifyIfChanged (*param, (float) change->value); }" code "${code}")
    string(REPLACE "if (data.numSamples != 0 || data.numInputs != 0 || data.numOutputs != 0)"
        "const SuzEQ::SatQueue::Scope satScope (satQueue);
        if (data.numSamples != 0 || data.numInputs != 0 || data.numOutputs != 0)" code "${code}")
    # REAPER reads envelopes into the process queue while the edit cursor
    # moves with transport stopped. Keep controller edits and flushes separate.
    # JUCE initialises the cached host type in the component constructor.
    string(REPLACE "processParameterChanges (*data.inputParameterChanges);"
        "{ const bool cursorRead = data.numSamples > 0 && data.processContext != nullptr
                                    && detail::PluginUtilities::getHostType().isReaper();
           const SuzEQ::HostInput inputScope (data.processMode == Vst::kOffline || (processContext.state & (Vst::ProcessContext::kPlaying | Vst::ProcessContext::kRecording)) != 0, cursorRead);
              processParameterChanges (*data.inputParameterChanges, satQueue); }" code "${code}")
    string(REPLACE "ContentWrapperComponent final : public Component"
        "ContentWrapperComponent final : public Component, public SuzEQ::ViewFrame" code "${code}")
    string(REPLACE "component->setSize (rect.getWidth(), rect.getHeight());"
        "component->acceptSize (rect.getWidth(), rect.getHeight());" code "${code}")
    string(REPLACE "if (canResize() == kResultFalse)"
        "if (component->isRequestedSize (*rectToCheck)) return kResultTrue;\n                    if (canResize() == kResultFalse)" code "${code}")
    string(REPLACE "lastBounds = getSizeToContainChild();"
        "initialiseView(); lastBounds = getSizeToContainChild();" code "${code}")
    string(FIND "${code}" "juce::Rectangle<int> getSizeToContainChild()" begin)
    string(FIND "${code}" "void checkHostWindowScaleFactor()" end)
    string(SUBSTRING "${code}" 0 ${begin} head)
    string(SUBSTRING "${code}" ${end} -1 tail)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/SuzEQ_VST3View.cpp")
    file(CONFIGURE OUTPUT "${output}" CONTENT
        "// Modified by Wiseman for SuzEQ on 2026-12-30. See NOTICE.md.\n${head}#include <ui/VST3View.inc>\n#if JUCE_WINDOWS && JUCE_WIN_PER_MONITOR_DPI_AWARE\n            ${tail}" @ONLY)
    string(REPLACE "${original}" "${output}" patched "${sources}")
    if(patched STREQUAL sources)
        message(FATAL_ERROR "JUCE VST3 source not found in ${sources}")
    endif()
    set_property(TARGET ${target} PROPERTY INTERFACE_SOURCES "${patched}")
endfunction()
suzeq_vst3_view()
