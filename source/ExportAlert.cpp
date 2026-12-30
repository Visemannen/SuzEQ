#include "ExportAlert.h"
#if defined(_WIN32)
 #include <windows.h>
 #include <string>
#endif

namespace SuzEQ
{
namespace
{
    alignas(std::atomic_ref<ExportAlert::Ticket>::required_alignment) ExportAlert::Ticket inProcess{};
}

ExportAlert::ExportAlert(int wrapper) : word(&inProcess)
{
#if defined(_WIN32)
    // Keep a handle as well as a view. Windows removes the name when the
    // last handle closes, even if the original view is still readable.
    const auto name=L"Local\\Wiseman.SuzEQ.Export.v1."+std::to_wstring(JucePlugin_PluginCode)
                   +L"."+std::to_wstring(wrapper);
    mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Ticket),name.c_str());
    if (mapping)
        if (auto view=MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(Ticket)))
            word=static_cast<Ticket*>(view);
#else
    (void)wrapper;
#endif
    joined=shared().load()>>32;
}

ExportAlert::~ExportAlert()
{
#if defined(_WIN32)
    if (word!=&inProcess) UnmapViewOfFile(word);
    if (mapping) CloseHandle(mapping);
#endif
}
}
