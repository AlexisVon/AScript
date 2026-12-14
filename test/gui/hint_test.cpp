// hint_test — HintProvider: alias scan, engine-order resolution, six pools,
// cache limit and manual invalidation. No widgets, no OpenCV needed.
#include "HintProvider.h"
#include "averify.h"
#include "core/core.h"
#include "core/meta.h"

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
    // Embedded metadata bundle: precedence, SHA-256 tamper rejection, sidecar fallback, libraryFiles()
    {
        auto makeBundle = [](const QByteArray& _json) {
            QByteArray payload;
            auto appendU16 = [&](quint16 v) {
                payload.append(char(v & 0xFF));
                payload.append(char((v >> 8) & 0xFF));
            };
            auto appendU32 = [&](QByteArray& dst, quint32 v) {
                dst.append(char(v & 0xFF));
                dst.append(char((v >> 8) & 0xFF));
                dst.append(char((v >> 16) & 0xFF));
                dst.append(char((v >> 24) & 0xFF));
            };
            appendU32(payload, 1);
            const QByteArray key("hint.json");
            appendU16(quint16(key.size()));
            payload.append(key);
            appendU32(payload, quint32(_json.size()));
            payload.append(_json);
            payload.append('\0');

            const std::string hex = alx::verify::exec(
                alx::verify::SHA_256, reinterpret_cast<const alx::uint_8*>(payload.constData()),
                static_cast<alx::uint_64>(payload.size()));
            QByteArray digest = QByteArray::fromHex(QByteArray::fromStdString(hex));

            QByteArray out;
            out.append("\x7f"
                       "ELF_DUMMY_PREFIX_0123456789",
                       27);
            out.append("AXC_META_JSBN_V1", 16);
            appendU32(out, 1);
            appendU32(out, quint32(payload.size()));
            out.append(digest);
            out.append(payload);
            out.append("TRAILING_BYTES");
            return out;
        };

        const QString embRoot = root + "/emb_case";
        QDir().mkpath(embRoot + "/link");
        const QByteArray embBlob = makeBundle("{\"functions\":{\"from_embedded\":[]}}");
        writeFile(embRoot + "/link/only_emb.so", embBlob);
        writeFile(embRoot + "/link/both.so", embBlob);
        writeFile(embRoot + "/link/both.json", "{\"functions\":{\"from_sidecar\":[]}}");
        writeFile(embRoot + "/link/plain.so", QByteArray("\x7f"
                                                         "ELF_NO_META"));

        QByteArray tampered = embBlob;
        const int idx = tampered.indexOf("from_embedded");
        if (idx >= 0) tampered[idx] = 'X';
        writeFile(embRoot + "/link/tampered.so", tampered);
        writeFile(embRoot + "/link/tampered_fb.so", tampered);
        writeFile(embRoot + "/link/tampered_fb.json", "{\"functions\":{\"from_fallback\":[]}}");

        HintProvider h;
        h.setProject(embRoot, {}, {});

        auto e1 = h.complete("link \"only_emb\" as e;\n", embRoot + "/s.axc", "e", "");
        check(e1.size() == 1 && e1[0].name == "from_embedded", "embedded: standalone .so without sidecar .json");

        auto e2 = h.complete("link \"both\" as b;\n", embRoot + "/s.axc", "b", "");
        check(e2.size() == 1 && e2[0].name == "from_embedded", "embedded: takes precedence over sidecar .json");

        auto e3 = h.complete("link \"tampered\" as t;\n", embRoot + "/s.axc", "t", "");
        check(e3.isEmpty(), "embedded: SHA-256 mismatch rejects tampered bundle");

        auto e4 = h.complete("link \"tampered_fb\" as tf;\n", embRoot + "/s.axc", "tf", "");
        check(e4.size() == 1 && e4[0].name == "from_fallback", "embedded: tampered bundle falls back to sidecar .json");

        const auto libs = h.libraryFiles();
        auto hasLib = [&](const QString& _name) {
            for (const auto& l : libs)
                if (l.name == _name) return true;
            return false;
        };
        check(hasLib("only_emb.so") && hasLib("both.so") && hasLib("tampered_fb.so") &&
                  !hasLib("plain.so") && !hasLib("tampered.so"),
              "embedded: libraryFiles() lists embedded or sidecar links and filters plain/tampered .so");
    }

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
        auto top = h.complete(text, root + "/s.axc", "o", "");
        check(top.size() == 3 && has(top, "list") && has(top, "show") && has(top, "grp") && !has(top, "*"),
              "area: root functions + static area at alias (excludes *)");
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

    // Reference parameters (&x) in JSON docs and .axc source scanning
    {
        writeFile(root + "/link/refmod.json",
                  "{\"functions\":{\"swap\":[{\"desc\":\"swap two vars\",\"param\":["
                  "{\"key\":\"a\",\"type\":\"any\",\"ref\":true,\"desc\":\"first\"},"
                  "{\"key\":\"&b\",\"type\":\"any\",\"desc\":\"second\"}]}]}}");
        writeFile(root + "/import/refsrc.axc", "def swap(&a, &b, n = 0) {\n    var t = a;\n}\n");
        HintProvider h;
        h.setProject(root, {}, {});
        const doc::Entry* je = h.resolveEntry("link \"refmod\" as r;\n", root + "/s.axc", "r", "swap");
        check(je && je->overloads.size() == 1 && je->overloads[0].params.size() == 2,
              "ref: json entry resolved");
        if (je && !je->overloads.isEmpty() && je->overloads[0].params.size() == 2) {
            const auto& p0 = je->overloads[0].params[0];
            const auto& p1 = je->overloads[0].params[1];
            check(p0.ref && p0.key == "a" && p0.displayKey() == "&a" && p0.placeholder() == "a",
                  "ref: json ref:true parsed cleanly");
            check(p1.ref && p1.key == "b" && p1.displayKey() == "&b" && p1.placeholder() == "b",
                  "ref: json &key prefix parsed cleanly");
            check(doc::paramSig(p0) == "&a: any", "ref: paramSig renders & prefix");
            check(doc::signatureHelpHtml(*je, 0, "Fira Code", 11).contains("&amp;a"),
                  "ref: signatureHelpHtml renders & prefix");
        }
        const doc::Entry* se = h.resolveEntry("import \"refsrc.axc\" as rs;\n", root + "/s.axc", "rs", "swap");
        check(se && se->overloads.size() == 1 && se->overloads[0].params.size() == 3,
              "ref: axc scanSource resolves def with & params");
        if (se && !se->overloads.isEmpty() && se->overloads[0].params.size() == 3) {
            const auto& p0 = se->overloads[0].params[0];
            const auto& p2 = se->overloads[0].params[2];
            check(p0.ref && p0.key == "a" && p0.placeholder() == "a" && doc::paramSig(p0) == "&a",
                  "ref: axc scanSource separates & from placeholder");
            check(!p2.ref && p2.key == "n", "ref: axc scanSource keeps value param non-ref");
        }
        const auto syms = HintProvider::scanLocalSymbols("def swap(&a, &b) { return a; }\n");
        auto hasLocal = [&](const QString& _name) {
            for (const auto& s : syms)
                if (s.item.name == _name) return true;
            return false;
        };
        check(hasLocal("swap") && hasLocal("a") && hasLocal("b"),
              "ref: scanLocalSymbols includes & params as local vars");
    }

    // Unified Hint Contract: static areas, heterogeneous prototypes, spawn/remove lifecycle, P1-P5 routing
    {
        writeFile(root + "/link/cv2.json",
                  "{"
                  "\"functions\":{"
                  "\"imread\":[{\"desc\":\"read image\",\"param\":[{\"key\":\"path\",\"type\":\"string\"}]}],"
                  "\"xform\":[{\"desc\":\"open xform\",\"param\":[{\"key\":\"key\",\"type\":\"string\"},{\"key\":\"img\",\"type\":\"image\"}],\"spawn\":{\"proto\":\"xform\",\"arg\":0}}],"
                  "\"open_cam\":[{\"desc\":\"open camera\",\"param\":[{\"key\":\"key\",\"type\":\"string\"}],\"spawn\":{\"proto\":\"cam\",\"arg\":0}}]"
                  "},"
                  "\"areas\":{"
                  "\"draw\":{\"desc\":\"in-place drawing\",\"functions\":{\"line\":[],\"rect\":[]}}"
                  "},"
                  "\"prototypes\":{"
                  "\"xform\":{\"desc\":\"chained transform\",\"functions\":{\"crop\":[],\"commit\":[]}},"
                  "\"cam\":{\"desc\":\"camera stream\",\"functions\":{\"grab\":[],\"close\":[]}}"
                  "}"
                  "}");

        HintProvider h;
        h.setProject(root, {}, {});

        // T2 & T3: Level-1 includes static area (with desc, call=false), excludes prototypes; Level-2 static area is isolated
        {
            const QString src = "link \"cv2\" as cv;\n";
            const auto l1 = h.complete(src, root + "/s.axc", "cv", "");
            check(has(l1, "imread") && has(l1, "draw") && !has(l1, "xform_proto") && !has(l1, "cam"),
                  "T2: level-1 includes top-level + static area, excludes prototypes");
            bool drawOk = false;
            for (const auto& d : l1)
                if (d.name == "draw" && !d.call && d.sig == "area" && d.desc == "in-place drawing") drawOk = true;
            check(drawOk, "T2: static area item has sig=area, desc, call=false");

            const auto l2 = h.complete(src, root + "/s.axc", "cv.draw", "");
            check(l2.size() == 2 && has(l2, "line") && has(l2, "rect") && !has(l2, "crop"),
                  "T3: static area cv.draw. isolated from prototypes");
        }

        // T4: Heterogeneous dynamic prototypes bound via literal string arguments
        {
            const QString src =
                "link \"cv2\" as cv;\n"
                "cv.xform(\"r1\", img);\n"
                "cv.open_cam(\"c1\");\n";
            const auto l1 = h.complete(src, root + "/s.axc", "cv", "", src.size());
            check(has(l1, "r1") && has(l1, "c1"), "T4: level-1 lists active literal instances");

            const auto r1 = h.complete(src, root + "/s.axc", "cv.r1", "", src.size());
            check(r1.size() == 2 && has(r1, "crop") && has(r1, "commit") && !has(r1, "grab"),
                  "T4: bound xform instance returns only xform methods");

            const auto c1 = h.complete(src, root + "/s.axc", "cv.c1", "", src.size());
            check(c1.size() == 2 && has(c1, "grab") && has(c1, "close") && !has(c1, "crop"),
                  "T4: bound cam instance returns only cam methods");
        }

        // T5: Comments & nested parens ignored by HintLexer
        {
            const QString src =
                "link \"cv2\" as cv;\n"
                "// cv.xform(\"fake1\", img);\n"
                "/* cv.xform(\"fake2\", img); */\n"
                "cv.xform(\"real\", f(1, (2 + 3)));\n";
            check(h.complete(src, root + "/s.axc", "cv.fake1", "", src.size()).isEmpty(),
                  "T5: line-commented spawn ignored");
            check(h.complete(src, root + "/s.axc", "cv.fake2", "", src.size()).isEmpty(),
                  "T5: block-commented spawn ignored");
            check(has(h.complete(src, root + "/s.axc", "cv.real", "", src.size()), "crop"),
                  "T5: nested parens in spawn call parsed");
            check(hint::isCommentOrStringAt(QStringLiteral("/* open comment"), 10),
                  "T5: isCommentOrStringAt detects unclosed block comment");
        }

        // T6: remove cv.r1 invalidates instance after cursor, keeps it before remove
        {
            const QString p1 = "link \"cv2\" as cv;\ncv.xform(\"r1\", img);\n";
            const QString p2 = "remove cv.r1;\n";
            const QString src = p1 + p2;
            check(has(h.complete(src, root + "/s.axc", "cv.r1", "", p1.size()), "crop"),
                  "T6: instance active before remove");
            check(h.complete(src, root + "/s.axc", "cv.r1", "", src.size()).isEmpty(),
                  "T6: instance removed after remove cv.r1");
        }

        // T7: Dynamic variable spawn degrades smoothly to union of all prototypes (P3)
        {
            const QString src =
                "link \"cv2\" as cv;\n"
                "cv.xform(k, img);\n";
            const auto dyn = h.complete(src, root + "/s.axc", "cv.anything", "", src.size());
            check(dyn.size() == 4 && has(dyn, "crop") && has(dyn, "grab"),
                  "T7: non-literal spawn falls back to prototype union");
        }

        // T8: Typo in pure-literal environment returns empty (P5)
        {
            const QString src =
                "link \"cv2\" as cv;\n"
                "cv.xform(\"r1\", img);\n";
            check(h.complete(src, root + "/s.axc", "cv.typo", "", src.size()).isEmpty(),
                  "T8: unknown segment in pure-literal env returns empty");
        }
    }

    // Unified DocModel parsing of core::document() (keywords + literals + builtins + $ext)
    {
        doc::Document base;
        const QByteArray bytes = QByteArray::fromStdString(alx::json_doc::to_string(core::document()));
        check(doc::parseDocumentBytes(bytes, QStringLiteral("$"), base), "unified: core::document() parses");
        check(!base.keywords.isEmpty() && !base.literals.isEmpty() && !base.builtins.isEmpty() && !base.entries.isEmpty(),
              "unified: all L1/L2 sections populated");
        bool vecBrackets = false;
        bool mapBrackets = false;
        for (const doc::Entry& e : base.builtins) {
            if (e.name == "vec" && !e.overloads.isEmpty() && e.overloads[0].brackets == "[]") vecBrackets = true;
            if (e.name == "map" && !e.overloads.isEmpty() && e.overloads[0].brackets == "{}") mapBrackets = true;
        }
        check(vecBrackets && mapBrackets, "unified: container builtin brackets driven by JSON");
    }

    // Incremental line lexer (HintLexer::tokenizeLine)
    {
        const QString s1 = QStringLiteral("var url = \"http://a/*b*/\"; // tail");
        const auto r1 = hint::tokenizeLine(s1);
        check(r1.endState == hint::BlockState::Normal && r1.tokens.size() == 6 &&
                  r1.tokens[3].kind == hint::TokenKind::String &&
                  r1.tokens[5].kind == hint::TokenKind::Comment,
              "linelex: // and /* inside string stay string");

        const QString s2 = QStringLiteral("var r = `line1");
        const auto r2 = hint::tokenizeLine(s2);
        check(r2.endState == hint::BlockState::InRawString && r2.tokens.last().kind == hint::TokenKind::String,
              "linelex: unterminated raw string carries state");
        const QString s3 = QStringLiteral("line2` + 0xff + 1.5e-2");
        const auto r3 = hint::tokenizeLine(s3, r2.endState);
        check(r3.endState == hint::BlockState::Normal && r3.tokens.size() == 5 &&
                  r3.tokens[0].kind == hint::TokenKind::String &&
                  r3.tokens[2].kind == hint::TokenKind::Number &&
                  r3.tokens[4].kind == hint::TokenKind::Number,
              "linelex: closing raw string + hex/float numbers");

        const QString s4 = QStringLiteral("/* open");
        const auto r4 = hint::tokenizeLine(s4);
        const QString s5 = QStringLiteral("mid");
        const auto r5 = hint::tokenizeLine(s5, r4.endState);
        const QString s6 = QStringLiteral("close */ $math_PI");
        const auto r6 = hint::tokenizeLine(s6, r5.endState);
        check(r4.endState == hint::BlockState::InBlockComment &&
                  r5.endState == hint::BlockState::InBlockComment &&
                  r6.endState == hint::BlockState::Normal && r6.tokens.size() == 2 &&
                  r6.tokens[0].kind == hint::TokenKind::Comment &&
                  r6.tokens[1].kind == hint::TokenKind::Extend,
              "linelex: multiline block comment + $extend");
    }

    // Embedded metadata bundle: precedence, SHA-256 tamper rejection, sidecar fallback, libraryFiles()
    {
        auto makeBundle = [](const QByteArray& _json) {
            QByteArray payload;
            auto appendU16 = [&](quint16 v) {
                payload.append(char(v & 0xFF));
                payload.append(char((v >> 8) & 0xFF));
            };
            auto appendU32 = [&](QByteArray& dst, quint32 v) {
                dst.append(char(v & 0xFF));
                dst.append(char((v >> 8) & 0xFF));
                dst.append(char((v >> 16) & 0xFF));
                dst.append(char((v >> 24) & 0xFF));
            };
            appendU32(payload, 1);
            const QByteArray key("hint.json");
            appendU16(quint16(key.size()));
            payload.append(key);
            appendU32(payload, quint32(_json.size()));
            payload.append(_json);
            payload.append('\0');

            const std::string hex = alx::verify::exec(
                alx::verify::SHA_256, reinterpret_cast<const alx::uint_8*>(payload.constData()),
                static_cast<alx::uint_64>(payload.size()));
            QByteArray digest = QByteArray::fromHex(QByteArray::fromStdString(hex));

            QByteArray out;
            out.append("\x7f"
                       "ELF_DUMMY_PREFIX_0123456789",
                       27);
            out.append("AXC_META_JSBN_V1", 16);
            appendU32(out, 1);
            appendU32(out, quint32(payload.size()));
            out.append(digest);
            out.append(payload);
            out.append("TRAILING_BYTES");
            return out;
        };

        const QString embRoot = root + "/emb_case";
        QDir().mkpath(embRoot + "/link");
        const QByteArray embBlob = makeBundle("{\"functions\":{\"from_embedded\":[]}}");
        writeFile(embRoot + "/link/only_emb.so", embBlob);
        writeFile(embRoot + "/link/both.so", embBlob);
        writeFile(embRoot + "/link/both.json", "{\"functions\":{\"from_sidecar\":[]}}");
        writeFile(embRoot + "/link/plain.so", QByteArray("\x7f"
                                                         "ELF_NO_META"));

        QByteArray tampered = embBlob;
        const int idx = tampered.indexOf("from_embedded");
        if (idx >= 0) tampered[idx] = 'X';
        writeFile(embRoot + "/link/tampered.so", tampered);
        writeFile(embRoot + "/link/tampered_fb.so", tampered);
        writeFile(embRoot + "/link/tampered_fb.json", "{\"functions\":{\"from_fallback\":[]}}");

        HintProvider h;
        h.setProject(embRoot, {}, {});

        auto e1 = h.complete("link \"only_emb\" as e;\n", embRoot + "/s.axc", "e", "");
        check(e1.size() == 1 && e1[0].name == "from_embedded", "embedded: standalone .so without sidecar .json");

        auto e2 = h.complete("link \"both\" as b;\n", embRoot + "/s.axc", "b", "");
        check(e2.size() == 1 && e2[0].name == "from_embedded", "embedded: takes precedence over sidecar .json");

        auto e3 = h.complete("link \"tampered\" as t;\n", embRoot + "/s.axc", "t", "");
        check(e3.isEmpty(), "embedded: SHA-256 mismatch rejects tampered bundle");

        auto e4 = h.complete("link \"tampered_fb\" as tf;\n", embRoot + "/s.axc", "tf", "");
        check(e4.size() == 1 && e4[0].name == "from_fallback", "embedded: tampered bundle falls back to sidecar .json");

        const auto libs = h.libraryFiles();
        auto hasLib = [&](const QString& _name) {
            for (const auto& l : libs)
                if (l.name == _name) return true;
            return false;
        };
        check(hasLib("only_emb.so") && hasLib("both.so") && hasLib("tampered_fb.so") &&
                  !hasLib("plain.so") && !hasLib("tampered.so"),
              "embedded: libraryFiles() lists embedded or sidecar links and filters plain/tampered .so");
    }

    QDir(root).removeRecursively();
    std::printf(failed ? "FAILED %d\n" : "ALL PASS\n", failed);
    return failed ? 1 : 0;
}
