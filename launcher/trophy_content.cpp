#include "trophy_content.h"

#include "trophies/trophy_store.h"

namespace fs = std::filesystem;

namespace aln {
namespace {

constexpr int kTrophyUser = 1;

} // namespace

TrophyPageContent LoadTrophyPage(const fs::path& app0, const fs::path& user_dir, std::string_view title_id,
                                 int ps4_language) {
    TrophyPageContent content;
    if (app0.empty()) {
        return content;
    }
    content.key_configured = trophies::LoadTrophyKey(user_dir).has_value();
    const trophies::TrophyMetadata metadata = trophies::LoadTrophyMetadata(app0, user_dir, title_id, ps4_language);
    content.pack = metadata.pack.status;
    content.np_comm_id = metadata.pack.np_comm_id;
    content.local_catalog = metadata.local_catalog;
    content.inferred_np_comm_id = metadata.pack.inferred_np_comm_id;
    content.state = TrophyPageState::kNoList;
    if (content.np_comm_id.empty()) {
        return content;
    }
    trophies::TrophyStore store(trophies::TrophyDirectory(user_dir, content.np_comm_id), content.np_comm_id, kTrophyUser);
    store.Load();
    if (metadata.set) {
        content.view = trophies::BuildTrophyView(*metadata.set, store);
        content.state = TrophyPageState::kList;
    } else {
        for (const auto& [id, time] : store.Unlocked()) {
            content.saved_unlocks.push_back({id, time});
        }
    }
    return content;
}

} // namespace aln
