// SPDX-License-Identifier: GPL-2.0-or-later
#include "pipeline_report.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>

#include "common/hash.h"
#include "common/serdes.h"
#include "net/json.h"
#include "test_temp_dir.h"
#include "video_core/renderer_vulkan/vk_pipeline_serialization.h"
#include "video_core/renderer_vulkan/vk_shader_recipes.h"

namespace fs = std::filesystem;
using namespace Serialization;
using namespace AlnPipelineReport;

namespace {
int checks{};
int failures{};
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #expr); } } while (0)

void WriteBlob(const fs::path& path, std::vector<u8> bytes) {
    PipelineCachePolicy::Seal(bytes);
    std::ofstream file(path, std::ios::binary);
    CHECK(bool(file.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()))));
}

void WriteCompute(const fs::path& folder, u64 program, u64 ordinal,
                  std::vector<u8> spec, const char* name) {
    const auto slot = HashCombine(program, ordinal);
    Archive meta;
    Writer write{meta};
    write.Write(ShaderMetaVersion);
    write.Write(ShaderBinaryVersion);
    write.Write(slot);
    write.Write(ordinal);
    write.Write(spec.data(), spec.size());
    const Shader::InfoPersistent info{Shader::HwStage::Compute, Shader::SwStage::Compute, program};
    write.Write(&info, sizeof(info));
    WriteBlob(folder / fmt::format("0x{:016x}.meta", slot), meta.TakeOff());
    Archive key;
    Writer header{key};
    header.Write(PipelineKeyVersion);
    header.Write(u32{1});
    header.Write(slot);
    WriteBlob(folder / name, key.TakeOff());
}

void TestReport() {
    const TestTempDir temp("tearaway-pipeline-report");
    const auto user = temp.path;
    CHECK(Read(user, "CUSA00562", "1.04").status == ScanStatus::NoCache);
    CHECK(Read(user, "../save", "1.04").status == ScanStatus::IncompatibleCache);
    const auto cache = user / "cache" / "CUSA00562-1.04";
    fs::create_directories(cache);
    CHECK(Read(user, "CUSA00562", "1.04").status == ScanStatus::IncompatibleCache);
    WriteBlob(cache / "identity.bin", PipelineCachePolicy::EncodeStoreIdentity(
        PipelineCachePolicy::CurrentStoreIdentity("CUSA00562", "1.04", ShaderBinaryVersion,
                                                  ShaderMetaVersion, PipelineKeyVersion, 1)));
    auto empty = Read(user, "CUSA00562", "1.04");
    CHECK(empty.status == ScanStatus::Ready && empty.recipes.empty());

    // Seed a shipped compute pipeline at a different permutation index. It must not be reported.
    const auto catalog = Vulkan::ShaderRecipes::ReadEmbeddedCatalog("1.04");
    CHECK(bool(catalog));
    bool copied = false;
    if (catalog) {
        std::set<u64> compute_slots;
        for (auto bytes : catalog->pipelines) {
            if (!PipelineCachePolicy::Unseal(bytes)) continue;
            Archive record{std::move(bytes)};
            Reader reader{record};
            u32 layout{}, compute{};
            reader.Read(layout);
            reader.Read(compute);
            if (layout == PipelineKeyVersion && compute == 1) {
                u64 slot{};
                reader.Read(slot);
                compute_slots.insert(slot);
            }
        }
        for (const auto& entry : catalog->shaders) {
            Archive record{std::vector<u8>(entry)};
            record.Advance(48);
            Reader reader{record};
            u32 size{}, ordinal{};
            u64 program{};
            reader.Read(size);
            const auto* spec = reader.Borrow(size);
            reader.Read(program);
            reader.Read(ordinal);
            if (compute_slots.contains(HashCombine(program, u64(ordinal)))) {
                WriteCompute(cache, program, ordinal + 1, {spec, spec + size}, "known.key");
                copied = true;
                break;
            }
        }
    }
    CHECK(copied);

    Shader::StageSpecialization spec{};
    spec.runtime_info.hw_stage = Shader::HwStage::Compute;
    spec.runtime_info.sw_stage = Shader::SwStage::Compute;
    Archive state;
    spec.Serialize(state);
    constexpr u64 play_shader = 0xff23456a789bcde1;
    const auto specialization = state.TakeOff();
    WriteCompute(cache, play_shader, 0, specialization, "new.key");
    WriteCompute(cache, play_shader, 1, specialization, "duplicate.key");
    std::ofstream(cache / "broken.key") << "missing checksum";
    std::ofstream(cache / "hidden.spv") << "MUST_NOT_LEAVE_THE_PC";
    const auto scan = Read(user, "CUSA00562", "1.04");
    CHECK(scan.status == ScanStatus::Ready);
    CHECK(scan.recipes.size() == 1 && scan.skipped == 1);
    const auto body = aln::PipelineReportBody(scan, 0, "CUSA00562", "1.04");
    CHECK(body.find("MUST_NOT_LEAVE_THE_PC") == body.npos && body.find("ff23456a789bcde1") != body.npos);
    const auto json = aln::net::Json::parse(body);
    CHECK(json && (*json)["title"].as_string() == "CUSA00562" && (*json)["pipelines"].size() == 1);
    CHECK(aln::PipelineReportBody(scan, 1, "CUSA00562", "1.04").empty());
    CHECK(!fs::exists(user / "pipeline-reports"));
    CHECK(!aln::PreparePipelineIssue(user, ""));
    CHECK(!aln::PreparePipelineIssue(user, R"({"format":1,"key_layout":11,"title":"../outside","version":"1.04","pipelines":[{}]})"));
    CHECK(!fs::exists(user / "pipeline-reports"));
    const auto issue = aln::PreparePipelineIssue(user, body);
    CHECK(issue.has_value());
    if (issue) {
        CHECK(issue->attachment.parent_path() == user / "pipeline-reports");
        CHECK(issue->attachment.extension() == ".txt");
        std::ifstream attachment(issue->attachment, std::ios::binary);
        const std::string contents{std::istreambuf_iterator<char>{attachment}, std::istreambuf_iterator<char>{}};
        CHECK(contents == body);
        CHECK(issue->url.starts_with("https://github.com/sumeriangod/tearaway-native/issues/new?title="));
        CHECK(issue->url.find("CUSA00562%201.04&body=") != std::string::npos);
        CHECK(issue->url.find(issue->attachment.filename().string()) != std::string::npos);
        CHECK(issue->url.find("ff23456a789bcde1") == std::string::npos);
        CHECK(issue->url.find_first_of(" \r\n") == std::string::npos);
        const auto second = aln::PreparePipelineIssue(user, body);
        CHECK(second && second->attachment != issue->attachment);
    }
    const auto blocked = user / "blocked";
    fs::create_directory(blocked);
    std::ofstream(blocked / "pipeline-reports") << "existing data";
    CHECK(!aln::PreparePipelineIssue(blocked, body));
}
} // namespace

int main(int argc, char** argv) {
    // Optional read-only check on a copy of a real user's cache.
    if (argc == 4) {
        const auto scan = Read(argv[1], argv[2], argv[3]);
        std::fprintf(stderr, "status=%d new=%zu skipped=%zu\n", int(scan.status), scan.recipes.size(), scan.skipped);
        std::puts(aln::PipelineReportBody(scan, 0, argv[2], argv[3]).c_str());
        return scan.status == ScanStatus::Ready ? 0 : 1;
    }
    TestReport();
    std::printf("pipeline report: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
