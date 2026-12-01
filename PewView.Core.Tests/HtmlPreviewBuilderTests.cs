using PewView.Core;

namespace PewView.Core.Tests;

public sealed class HtmlPreviewBuilderTests
{
    [Fact]
    public void BuildFromContentHandlesEmptyAndWhitespaceHtml()
    {
        var empty = HtmlPreviewBuilder.BuildFromContent("");
        var whitespace = HtmlPreviewBuilder.BuildFromContent("   \n\t ");

        Assert.True(empty.IsEmpty);
        Assert.Null(empty.PageTitle);
        Assert.Single(empty.Lines);
        Assert.Equal("<!-- empty -->", empty.Lines[0].Text);

        Assert.True(whitespace.IsEmpty);
        Assert.Equal("<!-- empty -->", whitespace.Lines[0].Text);
    }

    [Fact]
    public void BuildFromContentHandlesDoctypeWithoutElementTags()
    {
        var model = HtmlPreviewBuilder.BuildFromContent("<!DOCTYPE html>\n<!-- placeholder -->");

        Assert.True(model.IsEmpty);
        Assert.Equal(2, model.Lines.Count);
        Assert.Equal("<!doctype>", model.Lines[0].Text);
        Assert.Equal("<!-- no tags -->", model.Lines[1].Text);
    }

    [Fact]
    public void BuildFromContentExtractsDecodedTitleAndPrioritizesSemanticTags()
    {
        const string html = """
            <!doctype html>
            <html>
              <head>
                <title>News &amp; Docs &mdash; Home</title>
                <style>body { color: red; } .fake-tag { content: "<bogus>"; }</style>
                <script>const x = "<notATag>";</script>
              </head>
              <body>
                <div class="wrap"><span class="dot"></span></div>
                <header><nav>Links</nav></header>
                <main><section><article>Text</article></section></main>
                <footer>End</footer>
              </body>
            </html>
            """;

        var model = HtmlPreviewBuilder.BuildFromContent(html, maxInnerTags: 3);

        Assert.False(model.IsEmpty);
        Assert.StartsWith("News & Docs", model.PageTitle);
        Assert.Equal("html", model.Lines[0].Text);
        Assert.Equal("html", model.Lines[^1].Text);
        Assert.Equal(5, model.Lines.Count);
        Assert.DoesNotContain(model.Lines, l => l.Text is "bogus" or "notATag" or "script" or "style");
    }

    [Fact]
    public void BuildFromContentFallsBackToH1WhenTitleMissingAndClampsLongTag()
    {
        const string longTag = "customUnbelievablyLongHtmlElementTagName";
        var model = HtmlPreviewBuilder.BuildFromContent($"<{longTag}><h1>Welcome</h1></{longTag}>");

        Assert.False(model.IsEmpty);
        Assert.Equal("Welcome", model.PageTitle);
        Assert.EndsWith("…", model.Lines[0].Text);
        Assert.True(model.Lines[0].Text.Length <= 13);
    }
}
