// phonemizer.hpp - turning Hindi text into phonemes (IPA) for the speech engine. See ADR 0007.
//
// The sherpa-onnx build we ship cannot read Devanagari by itself. espeak-ng can, so the server runs
// it as a SEPARATE PROGRAM and passes the phonemes to the engine. Keeping it a separate program
// (it is GPL-3.0) keeps GPL code out of the PodClass binary.
//
// The pure helpers below (cleaning the output, UTF-8 to codepoints) are tested without espeak-ng.
#pragma once

#include <cstdint>
#include <memory>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

#include "domain/result.hpp"

namespace podclass::providers {

class IPhonemizer {
public:
    virtual ~IPhonemizer() = default;

    // One IPA string per sentence (espeak-ng starts a new line at a sentence end). `language` must be
    // "hi" for now. Errors: InvalidArgument (unsupported language / nothing to say),
    // ProviderUnavailable (the program is missing or failed), Cancelled.
    virtual Result<std::vector<std::string>> to_ipa(std::string_view language, std::string_view text,
                                                    std::stop_token token) = 0;

protected:
    IPhonemizer() = default;
    IPhonemizer(const IPhonemizer&) = default;
    IPhonemizer& operator=(const IPhonemizer&) = default;
};

// espeak-ng prints one line per sentence, marks a language switch as "(en)...(hi)" and may put "_"
// between words. This keeps the phonemes only: markers removed (English words inside Hindi keep their
// English phonemes), "_" -> space, blanks collapsed, empty lines dropped.
[[nodiscard]] std::vector<std::string> split_ipa_output(std::string_view raw);

// UTF-8 text -> Unicode codepoints. Malformed bytes become U+FFFD instead of being trusted.
[[nodiscard]] std::vector<std::int32_t> utf8_to_codepoints(std::string_view text);

// The "espeak-ng" program. `executable` is a path or a bare name found on PATH; characters that a shell
// could misread are refused. Fails (ProviderUnavailable) if `executable --version` does not answer
// "eSpeak NG ...": that is how the server learns Hindi is not available.
[[nodiscard]] Result<std::shared_ptr<IPhonemizer>> make_espeak_phonemizer(const std::string& executable);

}  // namespace podclass::providers
