#pragma once

class QString;
namespace plugin_runtime::workbench { class Workbench; }

enum class StagedNotification { Seed, Read, Fault };

void prepareStagedNotification(const QString& workspace, StagedNotification mode);
void exerciseStagedNotification(plugin_runtime::workbench::Workbench& host, const QString& workspace, StagedNotification mode);
void cleanupStagedNotification(const QString& workspace, StagedNotification mode);
