// SPDX-License-Identifier: GPL-2.0-or-later
#include "pipeline_report.h"

#include <algorithm>
#include <fmt/format.h>
#include <imgui.h>
#include <span>

#include "localization/ui_text.h"
#include "net/crypto.h"
#include "net/json.h"
#include "trg/launcher.h"
#include "utf8.h"

namespace aln {
using AlnPipelineReport::Format;
using AlnPipelineReport::KeyLayout;
using AlnPipelineReport::MaxBodyBytes;
using AlnPipelineReport::PipelinesPerBatch;
using AlnPipelineReport::Scan;
using AlnPipelineReport::ScanStatus;

namespace {

std::string Hex(std::uint64_t id) {
    return fmt::format("{:016x}", id);
}

std::string EncodeQuery(std::string_view value) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string encoded;
    for (const unsigned char c : value) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            encoded += char(c);
        } else {
            encoded += '%';
            encoded += hex[c >> 4];
            encoded += hex[c & 15];
        }
    }
    return encoded;
}

const char* ScanMessage(ScanStatus status) {
    switch (status) {
    case ScanStatus::Ready:
        return "This cache has no new pipelines to share.";
    case ScanStatus::NoCache:
        return "Play this version of the game to create a Vulkan cache.";
    case ScanStatus::IncompatibleCache:
        return "Play this version with the current build to update its Vulkan cache.";
    case ScanStatus::Unreadable:
        return "The pipeline catalog or cache could not be read.";
    }
    return "";
}

} // namespace

std::string PipelineReportBody(const Scan& scan, size_t batch, std::string_view title,
                               std::string_view version) {
    if (batch > scan.recipes.size() / PipelinesPerBatch ||
        batch * PipelinesPerBatch >= scan.recipes.size()) {
        return {};
    }
    auto header = net::Json::Object();
    header.set("format", Format);
    header.set("title", title);
    header.set("version", version);
    header.set("key_layout", KeyLayout);
    header.set("catalog", Hex(scan.catalog));
    auto body = header.dump();
    body.pop_back();
    body += ",\"pipelines\":[\n";
    const size_t first = batch * PipelinesPerBatch;
    for (const auto& recipe : std::span(scan.recipes).subspan(
             first, std::min(PipelinesPerBatch, scan.recipes.size() - first))) {
        auto item = net::Json::Object();
        item.set("kind", recipe.compute ? "compute" : "graphics");
        auto stages = net::Json::Array();
        for (const auto& stage : recipe.stages) {
            if (!stage.program) {
                stages.push(nullptr);
                continue;
            }
            auto identity = net::Json::Array();
            identity.push(Hex(stage.program));
            identity.push(Hex(stage.specialization));
            identity.push(stage.catalog_slot ? net::Json(Hex(stage.catalog_slot)) : net::Json(nullptr));
            stages.push(std::move(identity));
        }
        item.set("stages", std::move(stages));
        item.set("state", net::hex_encode(recipe.state.data(), recipe.state.size()));
        body += item.dump();
        body += ",\n";
    }
    body.resize(body.size() - 2);
    body += "\n]}";
    return body.size() <= MaxBodyBytes ? std::move(body) : std::string{};
}

std::optional<PipelineIssue> PreparePipelineIssue(const std::filesystem::path& user, std::string_view preview) {
    if (user.empty() || preview.empty() || preview.size() > MaxBodyBytes) {
        return std::nullopt;
    }
    const auto report = net::Json::parse(preview);
    if (!report || (*report)["format"].as_int() != Format || (*report)["key_layout"].as_int() != KeyLayout) {
        return std::nullopt;
    }
    const auto& title = (*report)["title"].as_string();
    const auto& version = (*report)["version"].as_string();
    const auto& recipes = (*report)["pipelines"];
    if ((title != "CUSA00562" && title != "CUSA01607") ||
        (version != "1.00" && version != "1.04") || !recipes.is_array() ||
        recipes.size() == 0 || recipes.size() > PipelinesPerBatch) {
        return std::nullopt;
    }

    const auto folder = user / "pipeline-reports";
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    if (error) {
        return std::nullopt;
    }
    const auto name = fmt::format("tearaway-pipelines-{}-{}-{:016x}.txt", title, version, net::random_u64());
    const auto attachment = folder / name;
    // Reserve a new attachment even if several launcher instances export at once.
    auto* out = trg::OpenFile(Utf8(attachment), "wbx");
    if (!out) {
        return std::nullopt;
    }
    const bool written = std::fwrite(preview.data(), 1, preview.size(), out) == preview.size();
    if (std::fclose(out) != 0 || !written) {
        trg::RemoveFile(Utf8(attachment));
        return std::nullopt;
    }

    const auto issue_title = fmt::format("Shader pipeline contribution for {} {}", title, version);
    const auto issue_body = fmt::format(
        "Pipeline recipes from Tearaway Native v{} on {} {}.\n\n"
        "This batch contains {} pipeline recipes.\n\n"
        "<!-- Attach `{}` from the folder opened by the launcher before creating the issue. -->",
        ALN_PORT_VERSION, title, version, recipes.size(), name);
    return PipelineIssue{attachment, "https://github.com/sumeriangod/tearaway-native/issues/new?title=" +
                                         EncodeQuery(issue_title) + "&body=" + EncodeQuery(issue_body)};
}

void PipelineReportPage::SelectBatch(size_t batch) {
    batch_ = batch;
    preview_ = PipelineReportBody(scan_, batch, title_, version_);
    saved_attachment_.clear();
    error_.clear();
}

void PipelineReportPage::Draw(trg::Ui& ui, const std::filesystem::path& user,
                              std::string_view title, std::string_view version) {
    std::string error;
    const auto finished = task_.Finish(&error);
    if (title_ != title || version_ != version) {
        title_ = title;
        version_ = version;
        pending_.reset();
        scan_ = {};
        scanned_ = false;
        preview_.clear();
        saved_attachment_.clear();
        error_.clear();
    } else if (finished != trg::Task::State::kIdle && finished != trg::Task::State::kRunning) {
        if (pending_) {
            scan_ = std::move(*pending_);
            pending_.reset();
            scanned_ = true;
            SelectBatch(0);
        }
        error_ = std::move(error);
    }
    if (title.empty()) {
        return;
    }
    ui.Heading("Shader pipelines");
    ImGui::BeginDisabled(task_.running());
    if (ui.ButtonRow("Contribute missing pipelines",
                     "Scan the selected game's Vulkan cache and review the recipes before sharing.",
                     scanned_ ? "Scan again" : "Preview pipelines")) {
        auto scan = std::make_shared<Scan>();
        if (task_.Start("Scanning Vulkan pipeline cache...", [scan, user, title = title_, version = version_](trg::Task& task) {
                *scan = AlnPipelineReport::Read(user, title, version, [&] { return task.cancelled(); });
                return std::string{};
            })) {
            pending_ = std::move(scan);
            preview_.clear();
            saved_attachment_.clear();
            error_.clear();
        }
    }
    if (task_.running()) {
        ui.Paragraph(task_.label().c_str());
    } else if (scanned_ && scan_.recipes.empty()) {
        ui.Paragraph(ScanMessage(scan_.status));
    }
    if (scanned_ && scan_.skipped) {
        ui.Paragraph(fmt::format(fmt::runtime(Tr("{} cache entries could not be exported.")), scan_.skipped).c_str());
    }
    if (!preview_.empty()) {
        const size_t batches = (scan_.recipes.size() + PipelinesPerBatch - 1) / PipelinesPerBatch;
        ui.Paragraph(fmt::format(fmt::runtime(Tr("{} new pipelines. Preview batch {} of {}.")), scan_.recipes.size(),
                                  batch_ + 1, batches).c_str());
        if (batches > 1) {
            ImGui::BeginDisabled(batch_ == 0);
            if (ImGui::Button(Tr("Previous batch"))) SelectBatch(batch_ - 1);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(batch_ + 1 == batches);
            if (ImGui::Button(Tr("Next batch"))) SelectBatch(batch_ + 1);
            ImGui::EndDisabled();
        }
        ui.EndRows();
        ImGui::InputTextMultiline("##pipeline-report-preview", preview_.data(), preview_.size() + 1,
                                  ImVec2(-FLT_MIN, 144.f * ui.scale()), ImGuiInputTextFlags_ReadOnly);
        if (ui.ButtonRow("Pipeline report", "This preview contains only pipeline settings and shader identifiers.",
                         "Copy preview")) {
            ImGui::SetClipboardText(preview_.c_str());
        }
        if (ui.ButtonRow("Share this batch",
                         "Save the preview and open a GitHub draft. Attach the file and publish it on GitHub.",
                         "Open GitHub issue")) {
            error_.clear();
            if (const auto issue = PreparePipelineIssue(user, preview_)) {
                saved_attachment_ = Utf8(issue->attachment.filename());
                trg::OpenInFileManager(Utf8(issue->attachment));
                trg::OpenUrl(issue->url);
            } else {
                error_ = Tr("Could not save the pipeline report. Check that your user folder is writable.");
            }
        }
        if (!saved_attachment_.empty()) {
            ui.Paragraph(fmt::format(fmt::runtime(Tr("Attach {} to the draft on GitHub.")), saved_attachment_).c_str());
        }
    } else if (!task_.running() && scanned_ && !scan_.recipes.empty()) {
        ui.Paragraph("Could not prepare this batch for sharing.");
    }
    ImGui::EndDisabled();
    if (!error_.empty()) {
        ui.Paragraph(error_.c_str());
    }
}

} // namespace aln
