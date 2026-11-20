#include "CourseHtml.h"
#include <gumbo.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

namespace graphics::html {
namespace {
/** @brief パーセント符号化を戻し、"_" を空白にします。不正な入力は false を返します。 */
bool DecodeTitle(std::string_view value, std::string& out) {
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    out.clear();
    for (std::size_t i = 0; i < value.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(value[i]);
        if (c == '%') {
            if (i + 2 >= value.size() || hex(value[i + 1]) < 0 || hex(value[i + 2]) < 0) return false;
            c = static_cast<unsigned char>(hex(value[i + 1]) * 16 + hex(value[i + 2]));
            i += 2;
        }
        if (c < 32 || c == 127 || c == '#' || c == '\\') return false;
        out += c == '_' ? ' ' : static_cast<char>(c);
    }
    return !out.empty();
}
std::string Escape(std::string_view s) {
    std::string out;
    for (char c : s) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        default: out += c;
        }
    }
    return out;
}
std::string Attr(const GumboElement& el, const char* name) {
    const auto* a = gumbo_get_attribute(&el.attributes, name);
    return a ? a->value : "";
}
bool HasClass(const std::string& classes, const std::string& token) {
    std::string padded = " " + classes + " ";
    for (auto& c : padded) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            c = ' ';
        }
    }
    return padded.find(" " + token + " ") != std::string::npos;
}
std::string ImageUrl(std::string src) {
    if (src.rfind("//", 0) == 0) {
        src = "https:" + src;
    }
    // サムネイルは thumb、原寸のまま埋め込まれた画像は upload から配信される
    if (src.rfind("https://thumb.wikimedia.org/", 0) != 0 &&
        src.rfind("https://upload.wikimedia.org/", 0) != 0) return {};
    if (src.find_first_of("\r\n\t\\") != std::string::npos) return {};
    return src;
}
const GumboNode* FindElement(const GumboNode* node, int depth,
                             bool (*matches)(const GumboElement&)) {
    if (!node || node->type != GUMBO_NODE_ELEMENT || depth > 96) return nullptr;
    const auto& e = node->v.element;
    if (matches(e)) return node;
    for (unsigned i = 0; i < e.children.length; ++i) {
        if (const auto* found = FindElement(static_cast<const GumboNode*>(e.children.data[i]),
                                            depth + 1, matches)) return found;
    }
    return nullptr;
}
/**
 * @brief 記事の本文にあたる要素を返します。
 * @details 通常ページ（/wiki/記事名）はメニューやサイドバーを含むので、本文の入れ物
 *          （#mw-content-text 内の .mw-parser-output）だけを対象にします。
 *          見つからなければ、本文だけのHTMLとみなして全体を返します。
 */
const GumboNode* ContentRoot(const GumboNode* root) {
    const auto* content = FindElement(root, 0, [](const GumboElement& e) {
        return Attr(e, "id") == "mw-content-text";
    });
    if (!content) return root;
    const auto* body = FindElement(content, 0, [](const GumboElement& e) {
        return HasClass(Attr(e, "class"), "mw-parser-output");
    });
    return body ? body : content;
}
struct Serializer {
    PreparedArticle result;
    std::size_t nodes = 0;
    std::size_t maxImages = kMaxImages;
    const std::unordered_set<std::string>* allowedImageUrls = nullptr;
    std::unordered_set<std::string> seenLinkTargets;
    std::unordered_set<std::string> seenCategories;
    void Visit(const GumboNode* node, int depth) {
        if (++nodes > 40000 || depth > 96) throw std::runtime_error("HTML structure limit");
        if (node->type == GUMBO_NODE_TEXT || node->type == GUMBO_NODE_WHITESPACE) {
            result.html += Escape(node->v.text.text);
            result.text += node->v.text.text;
            return;
        }
        if (node->type != GUMBO_NODE_ELEMENT) return;
        const auto& e = node->v.element;
        const std::string tag = gumbo_normalized_tagname(e.tag);
        const std::string cls = Attr(e, "class");
        // カテゴリは表示しない link 要素で届くので、読み飛ばす前に拾う
        if (tag == "link" && HasClass(Attr(e, "rel"), "mw:PageProp/Category")) {
            auto category = CategoryTitle(Attr(e, "href"));
            if (!category.empty() && seenCategories.insert(category).second) {
                result.categories.push_back(std::move(category));
            }
        }
        if (tag == "script" || tag == "style" || tag == "head" || tag == "link" ||
            tag == "iframe" || tag == "object" || tag == "svg" || tag == "form" ||
            tag == "nav" || tag == "noscript" || !Attr(e, "hidden").empty() ||
            gumbo_get_attribute(&e.attributes, "hidden")) return;
        for (const char* hidden : {"mw-editsection", "reference", "references", "reflist",
                                  "navbox", "metadata", "noprint", "toc"}) {
            if (HasClass(cls, hidden)) return;
        }
        const std::string allowed =
            " div span p h1 h2 h3 h4 h5 h6 a img figure figcaption table caption"
            " thead tbody tfoot tr th td ul ol li dl dt dd b strong i em small sub sup"
            " blockquote pre code br hr section ";
        const bool keep = !tag.empty() && allowed.find(" " + tag + " ") != std::string::npos;
        if (keep) {
            result.html += "<" + tag;
            if (tag == "a") {
                auto target = ArticleTarget(Attr(e, "href"));
                if (!target.empty() && !HasClass(cls, "new")) {
                    result.html += " data-course-target=\"" + Escape(target) + "\" href=\"#\"";
                    if (seenLinkTargets.insert(target).second) {
                        result.linkTargets.push_back(target);
                    }
                }
            }
            if (tag == "img") {
                auto url = ImageUrl(Attr(e, "src"));
                if (allowedImageUrls && allowedImageUrls->count(url) == 0) {
                    url.clear();
                }
                if (!url.empty()) {
                    auto it = std::find(result.imageUrls.begin(), result.imageUrls.end(), url);
                    if (it != result.imageUrls.end() || result.imageUrls.size() < maxImages) {
                        if (it == result.imageUrls.end()) {
                            result.imageUrls.push_back(url);
                        }
                        result.html += " src=\"" + Escape(url) + "\"";
                    }
                }
                result.html += " alt=\"" + Escape(Attr(e, "alt")) + "\"";
            }
            if (tag == "td" || tag == "th") {
                for (const char* name : {"colspan", "rowspan"}) {
                    const auto v = Attr(e, name);
                    if (!v.empty() && v.size() <= 2 &&
                        v.find_first_not_of("0123456789") == std::string::npos && std::stoi(v) > 0) {
                        result.html += " " + std::string(name) + "=\"" + v + "\"";
                    }
                }
            }
            if (HasClass(cls, "infobox") || HasClass(cls, "thumb") || HasClass(cls, "tright")) {
                result.html += " class=\"course-float\"";
            }
            result.html += ">";
        }
        for (unsigned i = 0; i < e.children.length; ++i) {
            Visit(static_cast<const GumboNode*>(e.children.data[i]), depth + 1);
        }
        if (keep && tag != "img" && tag != "br" && tag != "hr") {
            result.html += "</" + tag + ">";
        }
        // 段落や見出しの境目で語がつながらないよう、本文テキストは改行で区切る
        const std::string blocks =
            " div p h1 h2 h3 h4 h5 h6 figure figcaption table caption tr th td"
            " ul ol li dl dt dd blockquote pre br hr section ";
        if (keep && blocks.find(" " + tag + " ") != std::string::npos &&
            !result.text.empty() && result.text.back() != '\n') {
            result.text += '\n';
        }
    }
};
}
namespace {
/** @brief ASCII の英大文字だけを小文字にします（日本語など ASCII 以外のバイトは触りません）。*/
void AsciiToLower(std::string& text) {
    for (auto& c : text) {
        if (static_cast<unsigned char>(c) < 128) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
}
}
std::string CategoryTitle(const std::string& href) {
    std::string value = href;
    if (value.rfind("./", 0) == 0) {
        value.erase(0, 2);
    } else if (value.rfind("/wiki/", 0) == 0) {
        value.erase(0, 6);
    } else {
        return {};
    }
    value = value.substr(0, value.find('#'));
    std::string decoded;
    if (!DecodeTitle(value, decoded)) return {};
    const auto colon = decoded.find(':');
    if (colon == std::string::npos || colon + 1 >= decoded.size()) return {};
    auto prefix = decoded.substr(0, colon);
    AsciiToLower(prefix);
    if (prefix != "category" && prefix != "カテゴリ" && prefix != "カテゴリー") return {};
    return "Category:" + decoded.substr(colon + 1);
}
std::string ArticleTarget(const std::string& href) {
    std::string value = href;
    for (const char* prefix : {"https://ja.wikipedia.org", "//ja.wikipedia.org"}) {
        if (value.rfind(prefix, 0) == 0) {
            value.erase(0, std::char_traits<char>::length(prefix));
            break;
        }
    }
    if (value.rfind("/wiki/", 0) == 0) {
        value.erase(0, 6);
    } else if (value.rfind("./", 0) == 0) {
        value.erase(0, 2);
    } else {
        return {};
    }
    value = value.substr(0, value.find('#'));
    if (value.find('?') != std::string::npos) return {};
    std::string out;
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < value.size(); ++i) {
        unsigned char c = value[i];
        if (c == '%') {
            if (i + 2 >= value.size() || hex(value[i + 1]) < 0 || hex(value[i + 2]) < 0) return {};
            c = static_cast<unsigned char>(hex(value[i + 1]) * 16 + hex(value[i + 2]));
            i += 2;
        }
        if (c < 32 || c == 127 || c == '#' || c == '\\') return {};
        out += c == '_' ? ' ' : static_cast<char>(c);
    }
    if (out.empty()) return {};
    const auto colon = out.find(':');
    if (colon != std::string::npos) {
        auto prefix = out.substr(0, colon);
        AsciiToLower(prefix);
        for (const char* ns : {"file", "image", "category", "template", "help", "special",
                               "wikipedia", "wp", "media", "mediawiki", "portal", "project",
                               "user", "talk", "module", "draft",
                               "ファイル", "画像", "カテゴリ", "カテゴリー", "テンプレート",
                               "特別", "利用者", "ノート", "プロジェクト", "モジュール"}) {
            if (prefix == ns) return {};
        }
        if (prefix.find(" talk") != std::string::npos || prefix.find("‐ノート") != std::string::npos) return {};
    }
    return out;
}
std::vector<std::string> ExtractImageUrls(const std::string& html) {
    if (html.empty() || html.size() > kMaxHtmlBytes) return {};
    auto destroy = [](GumboOutput* p) { gumbo_destroy_output(&kGumboDefaultOptions, p); };
    std::unique_ptr<GumboOutput, decltype(destroy)> parsed(gumbo_parse(html.c_str()), destroy);
    if (!parsed) return {};
    Serializer s;
    s.maxImages = kMaxImageCandidates;
    try { s.Visit(ContentRoot(parsed->root), 0); }
    catch (const std::exception&) { return {}; }
    return std::move(s.result.imageUrls);
}
std::string ImageFileName(const std::string& url) {
    const std::string prefixes[] = {"https://thumb.wikimedia.org/wikipedia/",
                                    "https://upload.wikimedia.org/wikipedia/"};
    std::string path;
    for (const auto& prefix : prefixes) {
        if (url.rfind(prefix, 0) == 0) {
            path = url.substr(prefix.size());
        }
    }
    path = path.substr(0, path.find_first_of("?#"));
    std::vector<std::string> parts;
    for (std::size_t start = 0; start <= path.size();) {
        const std::size_t slash = std::min(path.find('/', start), path.size());
        parts.push_back(path.substr(start, slash - start));
        start = slash + 1;
    }
    // {wiki}/[thumb/]{h}/{hh}/{ファイル名}[/{幅}px-{ファイル名}]
    std::size_t index = 1;
    const bool isThumb = parts.size() > index && parts[index] == "thumb";
    if (isThumb) ++index;
    if (parts.size() != index + (isThumb ? 4 : 3) || parts[index].size() != 1 ||
        parts[index + 1].size() != 2) return {};
    const std::string& encoded = parts[index + 2];
    std::string name;
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] != '%') { name += encoded[i]; continue; }
        if (i + 2 >= encoded.size() || hex(encoded[i + 1]) < 0 || hex(encoded[i + 2]) < 0) return {};
        name += static_cast<char>(hex(encoded[i + 1]) * 16 + hex(encoded[i + 2]));
        i += 2;
    }
    return name;
}
PreparedArticle PrepareArticle(const std::string& title, const std::string& html,
                               const std::unordered_set<std::string>* allowedImageUrls) {
    if (html.empty() || html.size() > kMaxHtmlBytes) return {{}, {}, "HTML size limit or empty article"};
    auto destroy = [](GumboOutput* p) { gumbo_destroy_output(&kGumboDefaultOptions, p); };
    std::unique_ptr<GumboOutput, decltype(destroy)> parsed(gumbo_parse(html.c_str()), destroy);
    if (!parsed) return {{}, {}, "HTML parse failed"};
    Serializer s;
    s.allowedImageUrls = allowedImageUrls;
    s.result.html = "<!doctype html><html lang=\"ja\"><body><h1>" + Escape(title) + "</h1>";
    try { s.Visit(ContentRoot(parsed->root), 0); }
    catch (const std::exception& e) { return {{}, {}, e.what()}; }
    // CC BY-SA 4.0 の帰属表示。カップにならないようリンクにはしない。
    std::string articlePath = title;
    std::replace(articlePath.begin(), articlePath.end(), ' ', '_');
    s.result.html += "<p>この記事は Wikipedia「" + Escape(title) + "」(https://ja.wikipedia.org/wiki/" +
                     Escape(articlePath) + ") の内容を、レイアウト変更や一部省略のうえ表示しています。"
                     "本文のライセンスは CC BY-SA 4.0 です。執筆者は上記ページの履歴で確認できます。</p>";
    s.result.html += "</body></html>";
    return std::move(s.result);
}
RasterSize FitRaster(float width, float height, std::uint64_t maxPixels) {
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0 ||
        width > 65536 || height > 500000 || maxPixels == 0) return {};
    const double scale = std::min({1.0, 4096.0 / width, std::sqrt(static_cast<double>(maxPixels) / (static_cast<double>(width) * height))});
    RasterSize out;
    out.width = std::max(1u, static_cast<std::uint32_t>(std::floor(width * scale)));
    out.height = std::max(1u, static_cast<std::uint32_t>(std::floor(height * scale)));
    if (static_cast<std::uint64_t>(out.width) * out.height > maxPixels) return {};
    out.scaleX = out.width / width;
    out.scaleY = out.height / height;
    return out;
}
const std::string& CourseCss() {
    static const std::string css = R"CSS(
html, body { margin:0; padding:0; background:white; color:#202122; }
body { padding:18px; font-family:Meiryo; font-size:18px; line-height:1.55; }
h1 { font-size:36px; margin:0 0 14px; border-bottom:1px solid #a2a9b1; }
h2 { font-size:28px; margin:22px 0 9px; border-bottom:1px solid #a2a9b1; clear:both; }
h3,h4,h5,h6 { font-size:22px; margin:14px 0 7px; }
p { margin:7px 0; }
a[data-course-target] { color:#0645ad; background-color:#e6f2ff; text-decoration:underline; }
a[data-course-goal] { color:#806300; background-color:#fff4bb; }
table { border-collapse:collapse; max-width:100%; margin:11px 0; font-size:15px; }
th,td { border:1px solid #a2a9b1; padding:5px; }
th { background-color:#eaecf0; }
img { max-width:560px; max-height:700px; }
figure,.course-float { float:right; clear:right; width:560px; max-width:40%; margin:7px 0 11px 13px; }
figcaption,caption { font-size:13px; }
pre,code { white-space:normal; }
ul,ol { padding-left:27px; }
)CSS";
    return css;
}
}
