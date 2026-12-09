// hint_test — HintProvider: alias scan, engine-order resolution, six pools,
// cache limit and manual invalidation. No widgets, no OpenCV needed.
#include "HintProvider.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cstdio>

namespace {
    bool writeFile(const QString& _path, const QByteArray& _data) {
        QDir().mkpath(QFileInfo(_path).absolutePath());
        QFile f(_path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
        f.write(_data);
        return true;
    }

    bool has(const QList<CompletionItemData>& _items, const QString& _name) {
        for (const auto& d : _items)
            if (d.name == _name) return true;
        return false;
    }
} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    int failed = 0;
    auto check = [&](bool _ok, const char* _what) {
        std::printf("%s %s\n", _ok ? "PASS" : "FAIL", _what);
        if (!_ok) ++failed;
    };

    const QString root = QDir::tempPath() + QStringLiteral("/axc_hint_test");
    QDir(root).removeRecursively();
    QDir().mkpath(root + "/link");
    QDir().mkpath(root + "/import");
    // no .so on disk: link hints resolve the .json only
    writeFile(root + "/link/lib1.json",
              "{\"functions\":{"
              "\"alpha\":[{\"desc\":\"first\",\"param\":[{\"key\":\"x\",\"type\":\"int\",\"desc\":\"x\"}],"
              "\"ret\":{\"type\":\"int\",\"desc\":\"x\"}}],"
              "\"beta\":[]}}");
    writeFile(root + "/link/lib2.json",
              "{\"functions\":{\"list\":[],\"show\":[]},"
              "\"areas\":{"
              "\"*\":{\"functions\":{\"chat\":[{\"desc\":\"chat\",\"param\":[{\"key\":\"input\","
              "\"type\":\"string\",\"desc\":\"x\"}],\"ret\":{\"type\":\"string\",\"desc\":\"x\"}}],"
              "\"alive\":[]}},"
              "\"grp\":{\"functions\":{\"ping\":[]}}}}");
    writeFile(root + "/import/mod1.axc", "def alpha(a) { return a; }\nvar limit = 1;\n");

    {
        HintProvider h;
        h.setProject(root, {}, {});
        const QString text = QStringLiteral("link \"%1/link/lib1.so\" as a;\n").arg(root);
        auto one = h.complete(text, root + "/s.axc", "a", "al");
        check(one.size() == 1 && one[0].name == "alpha", "absolute link: name filter");
        check(one.size() == 1 && one[0].sig == "(x: int) → int", "absolute link: signature");
        check(one.size() == 1 && one[0].source == "lib1.so" && one[0].kind == CompletionItemData::Link,
              "absolute link: source and kind");
        auto all = h.complete(text, root + "/s.axc", "a", "");
        check(all.size() == 2, "absolute link: all functions");
        check(h.complete(text, root + "/s.axc", "a.any", "").isEmpty(), "no areas: deeper chain is empty");
        check(h.size() == 1, "absolute link: one cache entry");
    }

    {
        HintProvider h;
        h.setProject(root, {}, {});
        auto items = h.complete("link \"lib1\" as c;\n", root + "/s.axc", "c", "");
        check(items.size() == 2, "relative link: json without the .so");
        check(!items.isEmpty() && items[0].source == "lib1.so", "relative link: guessed source name");
    }

    {
        HintProvider h;
        h.setProject(root, {}, {});
        const QString text = "link \"lib2\" as o;\n";
        check(h.complete(text, root + "/s.axc", "o", "").size() == 2, "area: root functions at alias.");
        auto fn = h.complete(text, root + "/s.axc", "o.inst", "ch");
        check(fn.size() == 1 && fn[0].name == "chat" && fn[0].source == "lib2.so", "area: wildcard instance");
        check(h.complete(text, root + "/s.axc", "o.inst", "").size() == 2, "area: wildcard all methods");
        check(h.complete(text, root + "/s.axc", "o.grp", "pi").size() == 1, "area: named area");
    }

    {
        HintProvider h;
        h.setProject(root, {}, {});
        const QString text = "import \"mod1\" as m;\n";
        auto def = h.complete(text, root + "/s.axc", "m", "alp");
        check(def.size() == 1 && def[0].name == "alpha" && def[0].call, "import: source def");
        check(def.size() == 1 && def[0].sig == "(a)", "import: def signature");
        auto var = h.complete(text, root + "/s.axc", "m", "lim");
        check(var.size() == 1 && var[0].name == "limit" && !var[0].call, "import: var is not callable");
        check(var.size() == 1 && var[0].source == "mod1.axc" && var[0].kind == CompletionItemData::Import,
              "import: source and kind");
        check(h.complete(text, root + "/s.axc", "nope", "").isEmpty(), "unknown alias");
    }

    {
        HintProvider h;
        h.setProject(root, {}, {});
        auto items = h.complete("link \"lib1\" as c;\nvar c = 1;\n", root + "/s.axc", "c", "");
        check(items.size() == 2, "shadowed alias still hints");
    }

    {
        writeFile(root + "/import/bad.axp", "def fake() {}\n"); // not a product
        HintProvider h;
        h.setProject(root, {}, {});
        check(h.complete("import \"bad\" as b;\n", root + "/s.axc", "b", "").isEmpty(),
              "corrupt axp: no garbage hints");
    }

    {
        HintProvider h;
        h.setProject(root, {}, {});
        h.setLimit(1);
        h.complete("link \"lib1\" as c;\n", root + "/s.axc", "c", "");
        h.complete("import \"mod1\" as m;\n", root + "/s.axc", "m", "");
        check(h.size() == 1, "global LRU limit");
    }

    {
        HintProvider h;
        h.setProject(root, {}, {});
        const QString text = "import \"mod1\" as m;\n";
        check(h.complete(text, root + "/s.axc", "m", "extra").isEmpty(), "no diff: absent before");
        writeFile(root + "/import/mod1.axc", "def extra() {}\n");
        check(h.complete(text, root + "/s.axc", "m", "extra").isEmpty(), "no diff: cache is authoritative");
        h.clear();
        check(h.complete(text, root + "/s.axc", "m", "extra").size() == 1, "clear: reloads from disk");
    }

    {
        HintProvider h;
        h.setProject(root, {}, {});
        QList<QPair<QString, QString>> docs;
        docs.append({root + "/a.axc", "link \"lib1\" as c;\n"});
        docs.append({root + "/b.axc", "import \"mod1\" as m;\n"});
        h.reload(docs);
        check(h.size() == 2, "reload: both docs warmed");
        check(has(h.complete("link \"lib1\" as c;\n", root + "/a.axc", "c", "bet"), "beta"),
              "reload: cached complete");
    }

    // DocModel: E2 enums, resolveEntry, HTML rendering, search text, call context
    {
        writeFile(root + "/link/rich.json",
                  "{\"functions\":{"
                  "\"imread\":[{\"desc\":\"read an image file\",\"param\":["
                  "{\"key\":\"path\",\"type\":\"string\",\"desc\":\"file path\"},"
                  "{\"key\":\"mode\",\"type\":\"string\",\"optional\":true,\"default\":\"color\","
                  "\"desc\":\"color mode\",\"enum\":["
                  "{\"value\":\"color\",\"desc\":\"BGR 3-channel\"},"
                  "\"gray\",\"unchanged\"]}],"
                  "\"ret\":{\"type\":\"image\",\"desc\":\"decoded image\"}}]}}");
        HintProvider h;
        h.setProject(root, {}, {});
        const QString text = "link \"rich\" as cv;\n";
        const doc::Entry* e = h.resolveEntry(text, root + "/s.axc", "cv", "imread");
        check(e != nullptr && e->overloads.size() == 1, "doc: resolveEntry returns full entry");
        check(e && e->overloads[0].params.size() == 2 && e->overloads[0].params[1].enums.size() == 3,
              "doc: E2 enum parses both object and plain string");
        check(e && e->overloads[0].params[1].enums[0].value == "color" &&
                  e->overloads[0].params[1].enums[0].desc == "BGR 3-channel" &&
                  e->overloads[0].params[1].enums[1].value == "gray",
              "doc: E2 enum fields");
        check(e && e->overloads[0].params[1].defaultVal == "\"color\"", "doc: default value preserved");
        check(e && e->overloads[0].retType == "image" && e->overloads[0].retDesc == "decoded image",
              "doc: ret preserved");

        const QString detail = e ? doc::entryDetailHtml(*e) : QString();
        check(detail.contains("BGR 3-channel") && detail.contains("decoded image") && detail.contains("unchanged"),
              "doc: entryDetailHtml includes params, enums and ret");
        const QString hover = e ? doc::hoverHtml({e}, "Fira Code", 11) : QString();
        check(hover.contains("BGR 3-channel") && hover.contains("decoded image"),
              "doc: hoverHtml includes params, enums and ret");
        const QString sig = e ? doc::signatureHelpHtml(*e, 1, "Fira Code", 11) : QString();
        check(sig.contains("#fabd2f") && sig.contains("BGR 3-channel"),
              "doc: signatureHelpHtml highlights active param and shows enums");
        const QString search = e ? doc::entrySearchText(*e) : QString();
        check(search.contains("unchanged") && search.contains("bgr 3-channel"),
              "doc: entrySearchText indexes enum values and descs");

        const auto allOpts = e ? doc::enumOptionsFor(*e, 1) : QList<doc::EnumOption>{};
        check(allOpts.size() == 3, "doc: enumOptionsFor returns all options");
        const auto grOpts = e ? doc::enumOptionsFor(*e, 1, "gr") : QList<doc::EnumOption>{};
        check(grOpts.size() == 1 && grOpts[0].value == "gray", "doc: enumOptionsFor prefix filter");

        const auto c1 = doc::analyzeCallContext("cv.imread(\"a.png\", \"gr");
        check(c1.valid && c1.chain == "cv" && c1.funcName == "imread" && c1.argIndex == 1 &&
                  c1.inString && c1.stringPrefix == "gr",
              "callctx: link call inside string arg");
        const auto c2 = doc::analyzeCallContext("cv.resize(cv.imread(\"a,b\"), 640, 480, \"");
        check(c2.valid && c2.chain == "cv" && c2.funcName == "resize" && c2.argIndex == 3 &&
                  c2.inString && c2.stringPrefix.isEmpty(),
              "callctx: nested call with comma inside string");
        const auto c3 = doc::analyzeCallContext("$fs_open(\n  \"f.txt\",\n  \"r");
        check(c3.valid && c3.chain.isEmpty() && c3.funcName == "$fs_open" && c3.argIndex == 1 &&
                  c3.inString && c3.stringPrefix == "r",
              "callctx: multiline builtin call");
        const auto c4 = doc::analyzeCallContext("// cv.imread(\"a\", \"");
        check(!c4.valid, "callctx: ignores line comment");
        const auto c5 = doc::analyzeCallContext("cv.imread(\"a\"); x");
        check(!c5.valid, "callctx: closed call is not active");
    }

    QDir(root).removeRecursively();
    std::printf(failed ? "FAILED %d\n" : "ALL PASS\n", failed);
    return failed ? 1 : 0;
}
