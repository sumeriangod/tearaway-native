// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "aln_pipeline_report.h"
#include "trg/platform.h"

#include <memory>
#include <optional>
#include <string>

namespace trg {
class Ui;
}

namespace aln {

std::string PipelineReportBody(const AlnPipelineReport::Scan& scan, std::size_t batch,
                               std::string_view title, std::string_view version);

struct PipelineIssue {
    std::filesystem::path attachment;
    std::string url;
};

std::optional<PipelineIssue> PreparePipelineIssue(const std::filesystem::path& user, std::string_view preview);

class PipelineReportPage {
public:
    void Draw(trg::Ui& ui, const std::filesystem::path& user, std::string_view title, std::string_view version);

private:
    void SelectBatch(std::size_t batch);

    std::string title_;
    std::string version_;
    std::shared_ptr<AlnPipelineReport::Scan> pending_;
    AlnPipelineReport::Scan scan_;
    bool scanned_{};
    std::size_t batch_{};
    std::string preview_;
    std::string saved_attachment_;
    std::string error_;
    trg::Task task_;
};

} // namespace aln
