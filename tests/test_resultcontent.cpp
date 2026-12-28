// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtTest>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QSignalSpy>

#include "resultcontent.h"
#include "resultmetadata.h"
#include "resultdetailwindow.h"
#include "searchprovider.h"
#include "searchtab.h"

#include <QAction>
#include <QClipboard>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QTabWidget>
#include <QTreeWidgetItemIterator>
#include <QDialog>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QPointer>
#include <memory>

class TestResultContent : public QObject
{
    Q_OBJECT

private slots:
    void testPlainTextRendering()
    {
        ResultContent content;
        content.description = QStringLiteral("Simple plain text description with <tags> & symbols.");
        content.format = ResultContent::Format::PlainText;

        const auto rendered = Content::render(content);
        QCOMPARE(rendered.plainText, content.description);
        QVERIFY(rendered.html.contains(QStringLiteral("&lt;tags&gt;")));
        QVERIFY(rendered.html.contains(QStringLiteral("&amp;")));
        QVERIFY(!rendered.html.contains(QStringLiteral("<tags>")));
        QVERIFY(!rendered.truncated);
    }

    void testMarkdownFormatting()
    {
        ResultContent content;
        content.format = ResultContent::Format::Markdown;
        content.description = QStringLiteral(
            "# Main Heading\n\n"
            "This has **bold text**, *italic text*, and `inline code`.\n\n"
            "## Secondary Heading\n\n"
            "- Item Alpha\n"
            "- Item Beta\n\n"
            "| Key | Value |\n"
            "|---|---|\n"
            "| Version | 2.0 |\n"
            "| Status | Active |\n"
        );

        const auto rendered = Content::render(content);
        QVERIFY(rendered.html.contains(QStringLiteral("<h1>")));
        QVERIFY(rendered.html.contains(QStringLiteral("Main Heading")));
        QVERIFY(rendered.html.contains(QStringLiteral("<h2>")));
        QVERIFY(rendered.html.contains(QStringLiteral("Secondary Heading")));
        QVERIFY(rendered.html.contains(QStringLiteral("<b>bold text</b>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<i>italic text</i>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<code>inline code</code>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<ul>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<li>Item Alpha</li>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<li>Item Beta</li>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<table")));
        QVERIFY(rendered.html.contains(QStringLiteral("Version")));
        QVERIFY(rendered.html.contains(QStringLiteral("Active")));
        QVERIFY(!rendered.truncated);
    }

    void testAdversarialHtmlAndMaliciousLinks()
    {
        ResultContent content;
        content.format = ResultContent::Format::Markdown;
        content.description = QStringLiteral(
            "Hello <script>alert('pwned')</script>\n\n"
            "<iframe src=\"http://malicious.example.com\"></iframe>\n\n"
            "<img src=\"x\" onerror=\"alert(1)\" />\n\n"
            "[Unsafe Link](javascript:alert(1))\n\n"
            "[File Link](file:///etc/passwd)\n\n"
            "[Creds Link](https://user:password@example.com/api)\n\n"
            "[Safe Link](https://kde.org/announcements/)"
        );

        const auto rendered = Content::render(content);

        // Raw script/iframe/onerror must be neutralized and not appear as raw executable tags
        QVERIFY(!rendered.html.contains(QStringLiteral("<script>")));
        QVERIFY(!rendered.html.contains(QStringLiteral("<iframe>")));
        QVERIFY(!rendered.html.contains(QStringLiteral("onerror=")));

        // Dangerous links must not produce clickable anchors
        QVERIFY(!rendered.html.contains(QStringLiteral("href=\"javascript:")));
        QVERIFY(!rendered.html.contains(QStringLiteral("href=\"file:")));
        QVERIFY(!rendered.html.contains(QStringLiteral("user:password@")));

        // Safe link must be preserved
        QVERIFY(rendered.html.contains(QStringLiteral("href=\"https://kde.org/announcements/\"")));
    }

    void testLargePayloadTruncation()
    {
        ResultContent content;
        content.format = ResultContent::Format::Markdown;
        // Generate payload larger than 256 KiB limit
        content.description = QStringLiteral("Paragraph of repetitive content for size testing.\n\n").repeated(6000);
        QVERIFY(content.description.size() > 256 * 1024);

        const auto rendered = Content::render(content);
        QVERIFY(rendered.truncated);
        QVERIFY(rendered.html.contains(QStringLiteral("Additional content omitted at display limit")));
    }

    void testStructuredBlocksRendering()
    {
        ResultContent content;
        content.format = ResultContent::Format::StructuredBlocks;

        ContentBlock h;
        h.type = ContentBlock::Type::Heading;
        h.level = 2;
        h.text = QStringLiteral("Block Title");
        content.blocks.append(h);

        ContentBlock p;
        p.type = ContentBlock::Type::Paragraph;
        p.text = QStringLiteral("Block paragraph description.");
        content.blocks.append(p);

        ContentBlock code;
        code.type = ContentBlock::Type::CodeBlock;
        code.language = QStringLiteral("cpp");
        code.text = QStringLiteral("int x = 42;");
        content.blocks.append(code);

        ContentBlock list;
        list.type = ContentBlock::Type::List;
        list.items = {QStringLiteral("First"), QStringLiteral("Second")};
        content.blocks.append(list);

        ContentBlock table;
        table.type = ContentBlock::Type::Table;
        table.tableRows = {
            {QStringLiteral("Header 1"), QStringLiteral("Header 2")},
            {QStringLiteral("Data 1"), QStringLiteral("Data 2")}
        };
        content.blocks.append(table);

        ContentBlock fields;
        fields.type = ContentBlock::Type::FieldList;
        fields.fields = {
            {QStringLiteral("License"), QStringLiteral("GPL-3.0-or-later")},
            {QStringLiteral("Author"), QStringLiteral("KLookup Contributors")}
        };
        content.blocks.append(fields);

        const auto rendered = Content::render(content);
        QVERIFY(rendered.html.contains(QStringLiteral("<h2>Block Title</h2>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<p>Block paragraph description.</p>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<pre><code class=\"language-cpp\">int x = 42;</code></pre>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<li>First</li>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<th>Header 1</th>")));
        QVERIFY(rendered.html.contains(QStringLiteral("<td>Data 1</td>")));
        QVERIFY(rendered.html.contains(QStringLiteral("License:")));
        QVERIFY(rendered.html.contains(QStringLiteral("GPL-3.0-or-later")));
        QVERIFY(!rendered.truncated);
    }

    void testHierarchicalResultsInSearchTab()
    {
        SearchTab tab(QStringLiteral("plasma"));

        SearchResult parent;
        parent.id = QStringLiteral("parent-1");
        parent.title = QStringLiteral("KDE Plasma 6");
        parent.type = QStringLiteral("Desktop Environment");

        SearchResult child1;
        child1.id = QStringLiteral("child-1");
        child1.title = QStringLiteral("KWin Compositor");
        child1.parentId = QStringLiteral("parent-1");

        SearchResult child2;
        child2.id = QStringLiteral("child-2");
        child2.title = QStringLiteral("Breeze Theme");
        parent.children.append(child2);

        QList<SearchResult> results = {parent, child1};
        tab.addResults(QStringLiteral("KDE"), results, QStringLiteral("kde-provider"));

        auto *treeWidget = tab.findChild<QTreeWidget *>();
        QVERIFY(treeWidget);

        QCOMPARE(treeWidget->topLevelItemCount(), 1);
        QTreeWidgetItem *group = treeWidget->topLevelItem(0);
        QCOMPARE(group->text(0), QStringLiteral("KDE"));

        // Under group, parent-1 should be the top item
        QVERIFY(group->childCount() >= 1);
        QTreeWidgetItem *parentItem = group->child(0);
        QCOMPARE(parentItem->text(0), QStringLiteral("KDE Plasma 6"));

        // Children should be nested under parentItem
        QCOMPARE(parentItem->childCount(), 2);
        QCOMPARE(parentItem->child(0)->text(0), QStringLiteral("Breeze Theme"));
        QCOMPARE(parentItem->child(1)->text(0), QStringLiteral("KWin Compositor"));
    }

    void testTabAndDetachedWindowRenderingParity()
    {
        SearchResult res;
        res.id = QStringLiteral("item-42");
        res.title = QStringLiteral("Unified Rendering Item");
        res.type = QStringLiteral("Documentation");
        res.url = QStringLiteral("https://kde.org/docs/");

        ResultContent content;
        content.format = ResultContent::Format::Markdown;
        content.description = QStringLiteral("### Subtitle\n\nContent rendered uniformly across widgets.");

        ResultMetadata metadata;
        metadata.sections.append(Metadata::text(QStringLiteral("Category"), {QStringLiteral("Frameworks"), QStringLiteral("Plasma")}));

        // SearchTab
        SearchTab tab(QStringLiteral("query"));
        tab.addResults(QStringLiteral("Provider"), {res}, QStringLiteral("prov-id"));

        auto *tree = tab.findChild<QTreeWidget *>();
        QTreeWidgetItem *providerItem = tree->topLevelItem(0);
        QTreeWidgetItem *item = providerItem->child(0);
        item->setData(0, Qt::UserRole + 4, QVariant::fromValue(metadata));
        item->setData(0, Qt::UserRole + 5, QVariant::fromValue(content));

        emit tree->itemClicked(item, 0);

        auto *tabDetailsView = tab.findChild<QTextBrowser *>();
        QVERIFY(tabDetailsView);
        const QString tabHtml = tabDetailsView->toHtml();

        // ResultDetailWindow
        ResultDetailWindow window(res, QStringLiteral("Provider"), metadata, content);
        auto *windowDetailsView = window.findChild<QTextBrowser *>();
        QVERIFY(windowDetailsView);
        const QString windowHtml = windowDetailsView->toHtml();

        // Verify key structural elements are present identically in both
        QVERIFY(tabHtml.contains(QStringLiteral("Unified Rendering Item")));
        QVERIFY(windowHtml.contains(QStringLiteral("Unified Rendering Item")));
        QVERIFY(tabHtml.contains(QStringLiteral("Subtitle")));
        QVERIFY(windowHtml.contains(QStringLiteral("Subtitle")));
        QVERIFY(tabHtml.contains(QStringLiteral("https://kde.org/docs/")));
        QVERIFY(windowHtml.contains(QStringLiteral("https://kde.org/docs/")));
    }

    void testStructuredBlockBounds()
    {
        ResultContent content;
        content.format = ResultContent::Format::StructuredBlocks;

        // Add 500 blocks (exceeding kMaxBlocks = 200)
        for (int i = 0; i < 500; ++i) {
            ContentBlock p;
            p.type = ContentBlock::Type::Paragraph;
            p.text = QStringLiteral("Large paragraph text ").repeated(100);
            content.blocks.append(p);
        }

        const auto rendered = Content::render(content);
        QVERIFY(rendered.truncated);
        QVERIFY(rendered.html.size() <= 1024 * 1024 + 1024);
        QVERIFY(rendered.html.contains(QStringLiteral("display limit")));

        // Test huge table bounds
        ResultContent tableContent;
        tableContent.format = ResultContent::Format::StructuredBlocks;
        ContentBlock tbl;
        tbl.type = ContentBlock::Type::Table;
        for (int r = 0; r < 300; ++r) {
            QStringList row;
            for (int c = 0; c < 50; ++c) {
                row.append(QStringLiteral("Cell content ").repeated(10));
            }
            tbl.tableRows.append(row);
        }
        tableContent.blocks.append(tbl);
        const auto renderedTable = Content::render(tableContent);
        QVERIFY(renderedTable.truncated);
        QVERIFY(renderedTable.html.size() <= 1024 * 1024 + 1024);

        // Test deep metadata recursion bounds in renderResultHtml
        SearchResult res;
        res.title = QStringLiteral("Deep Metadata Test");
        QVariantMap root;
        QVariantMap *current = &root;
        for (int d = 0; d < 20; ++d) {
            QVariantMap next;
            (*current)[QStringLiteral("level_%1").arg(d)] = QStringLiteral("node_%1").arg(d);
            (*current)[QStringLiteral("child")] = next;
            current = &next;
        }
        res.additionalData = root;
        const QString html = Content::renderResultHtml(res, ResultContent());
        QVERIFY(!html.isEmpty());
        QVERIFY(html.size() < 1024 * 1024);
    }

    void testNestedListsInMarkdown()
    {
        ResultContent content;
        content.format = ResultContent::Format::Markdown;
        content.description = QStringLiteral(
            "- Level 1 A\n"
            "  - Level 2 A1\n"
            "  - Level 2 A2\n"
            "    - Level 3 A2a\n"
            "- Level 1 B\n"
        );

        const auto rendered = Content::render(content);
        QVERIFY(!rendered.truncated);
        QVERIFY(rendered.html.contains(QStringLiteral("Level 1 A")));
        QVERIFY(rendered.html.contains(QStringLiteral("Level 2 A1")));
        QVERIFY(rendered.html.contains(QStringLiteral("Level 3 A2a")));
        QVERIFY(rendered.html.contains(QStringLiteral("Level 1 B")));

        // Verify balanced ul tags
        int openUl = rendered.html.count(QStringLiteral("<ul>"));
        int closeUl = rendered.html.count(QStringLiteral("</ul>"));
        QCOMPARE(openUl, closeUl);
        QVERIFY(openUl >= 2);
    }

    void testHostControlledImagePolicy()
    {
        ResultContent content;
        content.format = ResultContent::Format::StructuredBlocks;
        ContentBlock img;
        img.type = ContentBlock::Type::Image;
        img.imageUrl = QUrl(QStringLiteral("https://kde.org/stuff/banner.png"));
        img.caption = QStringLiteral("Banner Preview");
        content.blocks.append(img);

        // Default: allowRemoteImages is false
        const auto defaultRender = Content::render(content);
        QVERIFY(!defaultRender.html.contains(QStringLiteral("<img src=")));
        QVERIFY(defaultRender.html.contains(QStringLiteral("Banner Preview")));
        QVERIFY(defaultRender.html.contains(QStringLiteral("https://kde.org/stuff/banner.png")));

        // Opt-in: allowRemoteImages is true
        Content::RenderOptions optIn;
        optIn.allowRemoteImages = true;
        const auto optInRender = Content::render(content, optIn);
        QVERIFY(optInRender.html.contains(QStringLiteral("<img src=\"https://kde.org/stuff/banner.png\"")));
        QVERIFY(optInRender.html.contains(QStringLiteral("max-height:400px;")));

        // Markdown image
        ResultContent mdContent;
        mdContent.format = ResultContent::Format::Markdown;
        mdContent.description = QStringLiteral("![Alt text](https://kde.org/logo.png)");

        const auto mdDefault = Content::render(mdContent);
        QVERIFY(!mdDefault.html.contains(QStringLiteral("<img src=")));
        QVERIFY(mdDefault.html.contains(QStringLiteral("https://kde.org/logo.png")));

        const auto mdOptIn = Content::render(mdContent, optIn);
        QVERIFY(mdOptIn.html.contains(QStringLiteral("<img src=\"https://kde.org/logo.png\"")));
    }

    void testAdversarialMarkdownNoHtmlMode()
    {
        ResultContent content;
        content.format = ResultContent::Format::Markdown;
        content.description = QStringLiteral(
            "<div onclick=\"malicious()\">Click me</div>\n\n"
            "<object data=\"data:text/html,<script>alert(1)</script>\"></object>\n\n"
            "<embed src=\"evil.swf\">\n\n"
            "<style>body { display: none; }</style>\n\n"
            "<link rel=\"stylesheet\" href=\"http://evil.com/style.css\">\n\n"
            "```html\n<div class=\"safe-code\">code block should be preserved</div>\n```"
        );

        const auto rendered = Content::render(content);
        QVERIFY(!rendered.html.contains(QStringLiteral("<div onclick")));
        QVERIFY(!rendered.html.contains(QStringLiteral("<object")));
        QVERIFY(!rendered.html.contains(QStringLiteral("<embed")));
        QVERIFY(!rendered.html.contains(QStringLiteral("<style>")));
        QVERIFY(!rendered.html.contains(QStringLiteral("<link rel")));
        // Fenced code block is safely escaped but readable
        QVERIFY(rendered.html.contains(QStringLiteral("&lt;div class=&quot;safe-code&quot;&gt;")));
    }

    void testSemanticSummaryOmitsRawAdditionalInfoAndUnknowns()
    {
        SearchResult res;
        res.id = QStringLiteral("1");
        res.title = QStringLiteral("Semantic Work");
        res.description = QStringLiteral("Concise synopsis.");
        res.url = QStringLiteral("https://example.org/work/1");
        res.additionalData.insert(QStringLiteral("status"), QStringLiteral("Publishing"));
        res.additionalData.insert(QStringLiteral("year"), 2024);
        res.additionalData.insert(QStringLiteral("rating"), QStringLiteral("8.9/10"));
        res.additionalData.insert(QStringLiteral("language"), QStringLiteral("unknown"));
        res.additionalData.insert(QStringLiteral("genres"), QStringList{QStringLiteral("Sci-Fi"), QStringLiteral("Mystery")});
        res.additionalData.insert(QStringLiteral("internal_cursor_id"), QStringLiteral("opaque_api_field_999"));

        const QString html = Content::renderResultHtml(res, {}, QStringLiteral("ExampleProvider"));
        QVERIFY(html.contains(QStringLiteral("Publishing")));
        QVERIFY(html.contains(QStringLiteral("2024")));
        QVERIFY(html.contains(QStringLiteral("8.9/10")));
        QVERIFY(html.contains(QStringLiteral("Sci-Fi")));
        QVERIFY(!html.contains(QStringLiteral("unknown")));
        QVERIFY(!html.contains(QStringLiteral("Additional Info")));
        QVERIFY(!html.contains(QStringLiteral("opaque_api_field_999")));
    }

    void testRawDataMenuAbsentWhenNoRawSources()
    {
        SearchTab tab(QStringLiteral("empty raw"));
        SearchResult plain;
        plain.id = QStringLiteral("p1");
        plain.title = QStringLiteral("Plain Result");
        tab.addResults(QStringLiteral("Plain"), {plain}, QStringLiteral("plain"));

        auto *tree = tab.findChild<QTreeWidget *>(QStringLiteral("resultsTree"));
        auto *item = tree->topLevelItem(0)->child(0);
        std::unique_ptr<QMenu> menu(tab.createResultMenu(item));
        QVERIFY(menu != nullptr);
        QVERIFY(menu->findChild<QAction *>(QStringLiteral("showRawData")) == nullptr);
        QVERIFY(menu->findChild<QMenu *>(QStringLiteral("showRawDataMenu")) == nullptr);
        QVERIFY(tab.findChild<QPushButton *>(QStringLiteral("rawDataButton"))->isHidden());

        ResultDetailWindow win(plain, QStringLiteral("Plain"));
        QVERIFY(win.findChild<QPushButton *>(QStringLiteral("detailRawDataButton")) == nullptr);
    }

    void testMultipleRawSourcesRedactionBoundingAndDialog()
    {
        SearchResult rich;
        rich.id = QStringLiteral("r1");
        rich.title = QStringLiteral("Rich Result");
        rich.additionalData.insert(QStringLiteral("api_key"), QStringLiteral("TOP_SECRET_SHOULD_REDACT"));
        rich.additionalData.insert(QStringLiteral("rawSources"), QVariantList{
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("api_json")},
                {QStringLiteral("label"), QStringLiteral("Original API JSON")},
                {QStringLiteral("mimeType"), QStringLiteral("application/json")},
                {QStringLiteral("provenance"), QStringLiteral("https://api.example.org/item/1")},
                {QStringLiteral("content"), QStringLiteral("{\"id\":1,\"authorization\":\"Bearer SECRET_BEARER\"}")}
            },
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("raw_html")},
                {QStringLiteral("label"), QStringLiteral("Raw HTML")},
                {QStringLiteral("mimeType"), QStringLiteral("text/html")},
                {QStringLiteral("content"), QStringLiteral("<script>alert(1)</script><p>Source</p>")}
            }
        });

        const auto sources = Content::extractRawSources(rich);
        QCOMPARE(sources.size(), 3);
        QVERIFY(!sources[0].content.contains(QStringLiteral("SECRET_BEARER")));
        QVERIFY(sources[0].content.contains(QStringLiteral("[REDACTED]")));
        QVERIFY(!sources[2].content.contains(QStringLiteral("TOP_SECRET_SHOULD_REDACT")));
        QVERIFY(sources[2].content.contains(QStringLiteral("[REDACTED]")));

        SearchTab tab(QStringLiteral("rich raw"));
        tab.addResults(QStringLiteral("Rich"), {rich}, QStringLiteral("rich"));
        auto *tree = tab.findChild<QTreeWidget *>(QStringLiteral("resultsTree"));
        auto *item = tree->topLevelItem(0)->child(0);
        std::unique_ptr<QMenu> menu(tab.createResultMenu(item));
        auto *subMenu = menu->findChild<QMenu *>(QStringLiteral("showRawDataMenu"));
        QVERIFY(subMenu != nullptr);
        auto *rawHtmlAct = subMenu->findChild<QAction *>(QStringLiteral("rawSource-raw_html"));
        QVERIFY(rawHtmlAct != nullptr);
        rawHtmlAct->trigger();

        auto *dialog = tab.findChild<QDialog *>(QStringLiteral("rawDataDialog"));
        QVERIFY(dialog != nullptr);
        auto *editor = dialog->findChild<QPlainTextEdit *>(QStringLiteral("rawDataText"));
        QVERIFY(editor != nullptr);
        QVERIFY(editor->isReadOnly());
        QCOMPARE(editor->toPlainText(), QStringLiteral("<script>alert(1)</script><p>Source</p>"));
        dialog->close();

        ResultDetailWindow win(rich, QStringLiteral("Rich"));
        QVERIFY(win.findChild<QPushButton *>(QStringLiteral("detailRawDataButton")) != nullptr);
    }
    void testRawInspectorTreeTextAndSelectionSnapshot()
    {
        QWidget parent;
        SearchResult source;
        source.title = QStringLiteral("Original result");
        source.additionalData.insert(QStringLiteral("rawSources"), QVariantList{QVariantMap{
            {QStringLiteral("id"), QStringLiteral("json")},
            {QStringLiteral("label"), QStringLiteral("Captured API JSON")},
            {QStringLiteral("mimeType"), QStringLiteral("application/json")},
            {QStringLiteral("provenance"), QStringLiteral("Fixture source")},
            {QStringLiteral("content"), QStringLiteral(R"({"items":[null,{"name":"<b>literal</b>","token":"hidden"},true],"empty":[]})")}
        }});
        const auto sources = Content::extractRawSources(source);
        QCOMPARE(sources.size(), 1);
        Content::showRawSourceDialog(sources.first(), &parent, source.title);
        auto *dialog = parent.findChild<QDialog *>(QStringLiteral("rawDataDialog"));
        QVERIFY(dialog && !dialog->isModal());
        QVERIFY(dialog->windowTitle().contains(source.title));
        auto *modes = dialog->findChild<QTabWidget *>(QStringLiteral("rawDataModes"));
        auto *tree = dialog->findChild<QTreeWidget *>(QStringLiteral("rawDataTree"));
        auto *text = dialog->findChild<QPlainTextEdit *>(QStringLiteral("rawDataText"));
        QVERIFY(modes && tree && text);
        QCOMPARE(modes->count(), 2);
        QCOMPARE(modes->currentWidget(), tree);
        QVERIFY(text->isReadOnly());
        QCOMPARE(text->toPlainText(), sources.first().content);
        QVERIFY(!text->toPlainText().contains(QStringLiteral("hidden")));
        QTreeWidgetItem *name = nullptr;
        bool sawNull = false, sawTrue = false, sawRedaction = false, sawEmpty = false;
        for (QTreeWidgetItemIterator it(tree); *it; ++it) {
            if ((*it)->text(0) == QStringLiteral("name")) name = *it;
            if ((*it)->text(0) == QStringLiteral("[0]") && (*it)->text(1) == QStringLiteral("null")) sawNull = true;
            if ((*it)->text(0) == QStringLiteral("[2]") && (*it)->text(1) == QStringLiteral("true")) sawTrue = true;
            if ((*it)->text(0) == QStringLiteral("token") && (*it)->text(1) == QStringLiteral("[REDACTED]")) sawRedaction = true;
            if ((*it)->text(0) == QStringLiteral("empty") && (*it)->childCount() == 0) sawEmpty = true;
        }
        QVERIFY(name && sawNull && sawTrue && sawRedaction && sawEmpty);
        QCOMPARE(name->text(1), QStringLiteral("<b>literal</b>"));
        auto *find = dialog->findChild<QLineEdit *>(QStringLiteral("rawDataSearch"));
        find->setText(QStringLiteral("literal"));
        emit find->returnPressed();
        QCOMPARE(tree->currentItem(), name);
        auto *copySelection = dialog->findChild<QPushButton *>(QStringLiteral("rawDataCopySelection"));
        QVERIFY(copySelection && copySelection->isEnabled());
        copySelection->click();
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("name\t<b>literal</b>"));
        modes->setCurrentWidget(text);
        // Selecting another result does not change this captured source.
        source.title = QStringLiteral("Another result");
        source.additionalData.clear();
        QCOMPARE(text->toPlainText(), sources.first().content);
        QVERIFY(dialog->windowTitle().contains(QStringLiteral("Original result")));
        modes->setCurrentWidget(tree);
        QCOMPARE(tree->currentItem(), name);
        dialog->findChild<QPushButton *>(QStringLiteral("rawDataCopy"))->click();
        QCOMPARE(QGuiApplication::clipboard()->text(), sources.first().content);
        QPointer<QDialog> guarded(dialog);
        dialog->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(guarded.isNull());
        Content::showRawSourceDialog(sources.first(), &parent);
        QVERIFY(parent.findChild<QDialog *>(QStringLiteral("rawDataDialog")));
    }

    void testRawInspectorMalformedAndLargeSources()
    {
        QWidget parent;
        Content::RawSourceDescriptor malformed{QStringLiteral("bad"), QStringLiteral("Malformed JSON"),
            QStringLiteral("application/json"), QStringLiteral("Synthetic source"), QStringLiteral("{\"broken\":")};
        Content::showRawSourceDialog(malformed, &parent);
        auto *dialog = parent.findChild<QDialog *>(QStringLiteral("rawDataDialog"));
        QVERIFY(dialog);
        QVERIFY(dialog->findChild<QTreeWidget *>(QStringLiteral("rawDataTree")) == nullptr);
        QCOMPARE(dialog->findChild<QPlainTextEdit *>(QStringLiteral("rawDataText"))->toPlainText(), malformed.content);
        dialog->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        QJsonArray array;
        for (int i = 0; i < 2200; ++i) array.append(i);
        Content::RawSourceDescriptor large{QStringLiteral("large"), QStringLiteral("Large JSON"),
            QStringLiteral("application/json"), QStringLiteral("Synthetic source"),
            QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact))};
        Content::showRawSourceDialog(large, &parent);
        dialog = parent.findChild<QDialog *>(QStringLiteral("rawDataDialog"));
        auto *tree = dialog->findChild<QTreeWidget *>(QStringLiteral("rawDataTree"));
        QVERIFY(tree != nullptr);
        QCOMPARE(tree->topLevelItemCount(), 2); // root and explicit display limit notice
        QVERIFY(tree->topLevelItem(0)->childCount() < array.size());
        QCOMPARE(dialog->findChild<QPlainTextEdit *>(QStringLiteral("rawDataText"))->toPlainText(), large.content);
    }

};

QTEST_MAIN(TestResultContent)
#include "test_resultcontent.moc"
