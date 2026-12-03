#pragma once
#include "builtin_ids.hpp"
#include "desktop_archive.hpp"
#include <plugin_runtime/module/qt_module.hpp>
#include <plugin_runtime/ui/output.hpp>
#include <QString>

namespace plugin_runtime::workbench {
inline constexpr char desktopLogServiceKey[] = "platform.desktop.runLog";
inline constexpr char desktopRunLogSinkKey[] = "platform.desktop.runLogSink";
inline constexpr char desktopLogBootstrapKey[] = "workbench.host.runLog";
inline constexpr char desktopLogOwnerKey[] = "platform.desktop.runLogOwner";

struct DesktopLogBootstrap {
    QString workspace, version;
};

/** Output-only capability for workbench plugins. */
class DesktopRunLogSink {
public:
    virtual ~DesktopRunLogSink() = default;
    virtual Result<std::uint64_t> write(std::string text, ui::OutputLevel level, ui::OutputDiagnostic diagnostic) = 0;
};

/** The launcher records the final cleanup receipt after the kernel finishes closing. */
class DesktopRunLogOwner : public DesktopRunLogSink {
public:
    virtual void finish(bool clean) = 0;
};
using DesktopRunLogOwnerHandle = std::shared_ptr<DesktopRunLogOwner>;

inline module::QtPlugin desktopLogsContract()
{
    return {desktopLogPluginId, {ServiceRequirement::of<DesktopLogBootstrap>({desktopLogBootstrapKey})},
        {ServiceOutput::of<ui::detail::DesktopArchiveHandle>({desktopLogServiceKey}),
         ServiceOutput::of<DesktopRunLogSink>({desktopRunLogSinkKey}),
         ServiceOutput::of<DesktopRunLogOwnerHandle>({desktopLogOwnerKey})}};
}

}
