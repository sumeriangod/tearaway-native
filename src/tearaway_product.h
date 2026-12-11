#pragma once

#define TEARAWAY_PORT_NAME "Tearaway Native"
#define TEARAWAY_TITLE "Tearaway Unfolded"
#define TEARAWAY_TITLE_W L"Tearaway Unfolded"
#define TEARAWAY_TITLE_ID "CUSA00562"
#define TEARAWAY_US_TITLE_ID "CUSA01607"

#ifdef __cplusplus
#include <string_view>

inline constexpr bool IsTearawayTitle(std::string_view title_id) {
    return title_id == TEARAWAY_TITLE_ID || title_id == TEARAWAY_US_TITLE_ID;
}
#endif
