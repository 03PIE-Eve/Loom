#pragma once

#include <QString>

namespace plugin_runtime::workbench { class Workbench; }

enum class OutputArchivePhase { HistorySeed, HistoryRead, PublicationSeed, PublicationRead };
void exerciseOutputArchive(plugin_runtime::workbench::Workbench& host, const QString& workspace, OutputArchivePhase phase);
