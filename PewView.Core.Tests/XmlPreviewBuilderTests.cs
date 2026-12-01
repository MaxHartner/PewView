using PewView.Core;

namespace PewView.Core.Tests;

public sealed class XmlPreviewBuilderTests
{
    [Fact]
    public void BuildFromContentHandlesEmptyAndWhitespaceFiles()
    {
        var empty = XmlPreviewBuilder.BuildFromContent("");
        var whitespace = XmlPreviewBuilder.BuildFromContent("   \r\n\t  ");

        Assert.True(empty.IsEmpty);
        Assert.Single(empty.Lines);
        Assert.Equal("<!-- empty -->", empty.Lines[0].Text);
        Assert.Equal(XmlPreviewLineKind.Comment, empty.Lines[0].Kind);

        Assert.True(whitespace.IsEmpty);
        Assert.Equal("<!-- empty -->", whitespace.Lines[0].Text);
    }

    [Fact]
    public void BuildFromContentHandlesDeclarationWithoutTags()
    {
        var model = XmlPreviewBuilder.BuildFromContent("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!-- just a note -->");

        Assert.True(model.IsEmpty);
        Assert.Equal(2, model.Lines.Count);
        Assert.Equal("<?xml ?>", model.Lines[0].Text);
        Assert.Equal(XmlPreviewLineKind.Declaration, model.Lines[0].Kind);
        Assert.Equal("<!-- no tags -->", model.Lines[1].Text);
    }

    [Fact]
    public void BuildFromContentHandlesSingleUnbelievablyLongTag()
    {
        const string longTag = "thisIsAnUnbelievablyLongSingleXmlElementTagNameThatNeverEndsAndKeepsGoing";
        var model = XmlPreviewBuilder.BuildFromContent($"<{longTag}>content</{longTag}>");

        Assert.False(model.IsEmpty);
        Assert.Equal(2, model.Lines.Count);
        Assert.Equal(XmlPreviewLineKind.OpenTag, model.Lines[0].Kind);
        Assert.Equal(XmlPreviewLineKind.CloseTag, model.Lines[1].Kind);
        Assert.EndsWith("…", model.Lines[0].Text);
        Assert.True(model.Lines[0].Text.Length <= 13);
        Assert.Equal(model.Lines[0].Text, model.Lines[1].Text);
    }

    [Fact]
    public void BuildFromContentHandlesSingleSelfClosingTag()
    {
        var model = XmlPreviewBuilder.BuildFromContent("<heartbeat status=\"ok\" />");

        Assert.False(model.IsEmpty);
        Assert.Single(model.Lines);
        Assert.Equal("heartbeat", model.Lines[0].Text);
        Assert.Equal(XmlPreviewLineKind.SelfClosingTag, model.Lines[0].Kind);
    }

    [Fact]
    public void BuildFromContentSamplesDistinctTagsDeterministicallyWithRootBookends()
    {
        const string xml = """
            <?xml version="1.0"?>
            <!-- recipe document -->
            <recipe>
              <title>Kaiserschmarrn</title>
              <ingredients>
                <ingredient>Flour</ingredient>
                <ingredient>Milk</ingredient>
                <sugar>2 tbsp</sugar>
              </ingredients>
              <instructions>
                <step>Mix</step>
                <step>Cook</step>
              </instructions>
              <nutrition>
                <calories>540</calories>
              </nutrition>
            </recipe>
            """;

        var first = XmlPreviewBuilder.BuildFromContent(xml, maxInnerTags: 3);
        var second = XmlPreviewBuilder.BuildFromContent(xml, maxInnerTags: 3);

        Assert.False(first.IsEmpty);
        Assert.Equal(first.Lines, second.Lines);
        Assert.Equal("recipe", first.Lines[0].Text);
        Assert.Equal(XmlPreviewLineKind.OpenTag, first.Lines[0].Kind);
        Assert.Equal("recipe", first.Lines[^1].Text);
        Assert.Equal(XmlPreviewLineKind.CloseTag, first.Lines[^1].Kind);
        Assert.Equal(5, first.Lines.Count);

        var innerNames = first.Lines.Skip(1).Take(3).Select(l => l.Text).ToArray();
        Assert.Equal(3, innerNames.Distinct().Count());
        Assert.DoesNotContain("recipe", innerNames);
    }

    [Fact]
    public void BuildFromContentStripsLongNamespacePrefixBeforeClamping()
    {
        var model = XmlPreviewBuilder.BuildFromContent(
            "<soapenv:Envelope><soapenv:Body><item/></soapenv:Body></soapenv:Envelope>");

        Assert.Equal("Envelope", model.Lines[0].Text);
        Assert.Contains(model.Lines, l => l.Text == "soapenv:Body");
    }
}
