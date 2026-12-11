#include "services/podcast_validator.hpp"

#include <algorithm>
#include <set>

#include "services/language_check.hpp"

namespace podclass::services {
namespace {

using nlohmann::json;

bool contains_any(std::string_view text, std::initializer_list<std::string_view> parts) {
    return std::any_of(parts.begin(), parts.end(), [&](std::string_view p) { return text.find(p) != std::string_view::npos; });
}

// Things that sound wrong when read aloud: markup, code, links and stage directions.
bool has_unspeakable(std::string_view t) {
    if (contains_any(t, {"$$", "\\(", "\\[", "\\frac", "```", "http://", "https://", "www.", "<", ">", "**", "__", "##"})) return true;
    for (std::size_t i = 0; i < t.size(); ++i) {
        // "(laughs)", "[pause]", "*sighs*": a short bracketed or starred direction
        const char open = t[i];
        const char close = open == '(' ? ')' : open == '[' ? ']' : open == '*' ? '*' : '\0';
        if (close == '\0') continue;
        const auto end = t.find(close, i + 1);
        if (end != std::string_view::npos && end - i <= 40) {
            const auto inner = t.substr(i + 1, end - i - 1);
            // A parenthesis with real words in it is allowed ("the speed (in metres per second)"): directions are 1-2 words.
            if (count_words(inner) <= 2 && !inner.empty()) return true;
        }
    }
    return false;
}

bool starts_with_utf8_bom_or_control(std::string_view t) { return !t.empty() && static_cast<unsigned char>(t[0]) < 0x20; }

}  // namespace

json podcast_schema_for_llm(int host_count) {
    json roles = json::array();
    for (const auto r : hosts_for(host_count)) roles.push_back(std::string(to_id(r)));
    return {{"type", "object"},
            {"properties",
             {{"title", {{"type", "string"}}},
              {"language", {{"type", "string"}, {"enum", {"en", "hi"}}}},
              {"turns",
               {{"type", "array"},
                {"items",
                 {{"type", "object"},
                  {"properties", {{"speaker", {{"type", "string"}, {"enum", roles}}}, {"text", {{"type", "string"}}}}},
                  {"required", {"speaker", "text"}}}}}}}},
            {"required", {"title", "language", "turns"}}};
}

Result<PodcastScript> script_from_json(const json& v) {
    auto fail = [](std::string m) { return Result<PodcastScript>(Error{ErrorCode::ParseError, std::move(m)}); };
    if (!v.is_object()) return fail("the script must be a JSON object");
    if (!v.contains("title") || !v["title"].is_string()) return fail("the script needs a title");
    if (!v.contains("language") || !v["language"].is_string()) return fail("the script needs a language");
    if (!v.contains("turns") || !v["turns"].is_array()) return fail("the script needs a list of turns");
    PodcastScript s;
    s.title = v["title"].get<std::string>();
    s.language = v["language"].get<std::string>();
    std::size_t n = 0;
    for (const auto& t : v["turns"]) {
        ++n;
        if (!t.is_object() || !t.contains("speaker") || !t["speaker"].is_string() || !t.contains("text") || !t["text"].is_string()) {
            return fail("turn " + std::to_string(n) + " needs a speaker and text");
        }
        const auto role = host_role_from_id(t["speaker"].get<std::string>());
        if (!role) return fail("turn " + std::to_string(n) + " has an unknown speaker (use presenter, expert or student)");
        s.turns.push_back({*role, t["text"].get<std::string>()});
    }
    return s;
}

json script_to_json(const PodcastScript& s) {
    json turns = json::array();
    for (const auto& t : s.turns) turns.push_back({{"speaker", std::string(to_id(t.speaker))}, {"text", t.text}});
    return {{"title", s.title}, {"language", s.language}, {"turns", turns}};
}

std::vector<std::string> find_script_problems(const PodcastScript& s, int host_count, const PodcastLimits& lim, std::size_t max_problems) {
    std::vector<std::string> out;
    auto add = [&](std::string p) {
        if (out.size() < max_problems) out.push_back(std::move(p));
    };
    const auto roles = hosts_for(host_count);
    if (roles.empty()) {
        add("An episode has 2 or 3 hosts.");
        return out;
    }
    if (s.language != "en" && s.language != "hi") add("The language must be en or hi.");
    if (s.title.empty() || s.title.size() > lim.max_title_chars) add("The title must be between 1 and " + std::to_string(lim.max_title_chars) + " characters.");
    if (s.turns.size() < lim.min_turns) add("The script needs at least " + std::to_string(lim.min_turns) + " turns.");
    if (s.turns.size() > lim.max_turns) add("The script has more than " + std::to_string(lim.max_turns) + " turns.");
    if (total_words(s) > lim.max_total_words) add("The script is longer than " + std::to_string(lim.max_total_words) + " words.");

    std::set<std::string> seen_texts;
    for (std::size_t i = 0; i < s.turns.size(); ++i) {
        const auto& t = s.turns[i];
        const std::string where = "Turn " + std::to_string(i + 1);
        if (std::find(roles.begin(), roles.end(), t.speaker) == roles.end()) {
            add(where + " is spoken by the " + std::string(role_title(t.speaker)) + ", who is not in this episode.");
        }
        const auto words = count_words(t.text);
        if (t.text.size() > lim.max_turn_chars) add(where + " is too long; split it into shorter turns.");
        if (words == 0) add(where + " is empty.");
        else if (words < 3 && t.speaker != HostRole::Student) add(where + " is too short to be worth a turn.");
        if (has_unspeakable(t.text) || starts_with_utf8_bom_or_control(t.text)) {
            add(where + " contains markup, a link, an equation or a stage direction; write only the words that are spoken.");
        }
        if (i > 0 && s.turns[i - 1].speaker == t.speaker) add(where + " has the same speaker as the turn before; merge them.");
        if (words >= 3 && !seen_texts.insert(t.text).second) add(where + " repeats an earlier turn word for word.");
    }
    if (!s.turns.empty()) {
        if (s.turns.front().speaker != HostRole::Presenter) add("The presenter must speak first.");
        if (s.turns.back().speaker != HostRole::Presenter) add("The presenter must speak last, with a short summary.");
    }
    for (const auto role : roles) {
        const auto n = std::count_if(s.turns.begin(), s.turns.end(), [&](const PodcastTurn& t) { return t.speaker == role; });
        if (n < 2) add("The " + std::string(role_title(role)) + " must speak at least twice.");
    }
    // The language of the spoken words, judged by the script of the letters.
    std::string all;
    for (const auto& t : s.turns) all += t.text + "\n";
    if ((s.language == "en" || s.language == "hi") && !spoken_text_fits_language(all, s.language)) {
        add(s.language == "hi" ? "The script must be written in Hindi (Devanagari script); English technical terms are fine."
                               : "The script must be written in English.");
    }
    return out;
}

Result<PodcastScript> parse_script(std::string_view text, int host_count, std::string_view language, const PodcastLimits& limits) {
    const json doc = json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded()) return Error{ErrorCode::ParseError, "the model did not return valid JSON"};
    auto script = script_from_json(doc);
    if (!script) return script;
    if (script->language != language) {
        return Error{ErrorCode::ParseError, "the script is marked as " + script->language + " but " + std::string(language) + " was requested"};
    }
    const auto problems = find_script_problems(*script, host_count, limits);
    if (!problems.empty()) {
        std::string joined;
        for (const auto& p : problems) joined += (joined.empty() ? "" : " ") + p;
        return Error{ErrorCode::ParseError, joined};
    }
    return script;
}

}  // namespace podclass::services
