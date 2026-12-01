using System.Text;

namespace PewView.Core;

public enum XmlPreviewLineKind
{
    OpenTag,
    SelfClosingTag,
    CloseTag,
    Declaration,
    Comment
}

public sealed record XmlPreviewLine(
    string Text,
    int IndentLevel,
    XmlPreviewLineKind Kind,
    int ColorIndex);

public sealed record XmlPreviewModel(
    bool IsEmpty,
    IReadOnlyList<XmlPreviewLine> Lines);

public static class XmlPreviewBuilder
{
    private const int MaxReadCharacters = 256 * 1024;
    private const int PreferredMaxTagLength = 15;
    private const int AbsoluteMaxTagLength = 13;
    private const int AbsoluteMaxSingleTagLength = 13;

    private sealed record DiscoveredTag(string Name, int Depth, bool SelfClosing, int Order);

    public static XmlPreviewModel BuildFromFile(string filePath, int maxInnerTags = 3)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(filePath);
        if (!File.Exists(filePath))
        {
            throw new FileNotFoundException("The XML file could not be found.", filePath);
        }

        using var reader = new StreamReader(filePath, Encoding.UTF8, detectEncodingFromByteOrderMarks: true);
        var buffer = new char[MaxReadCharacters];
        var read = reader.ReadBlock(buffer, 0, buffer.Length);
        return BuildFromContent(new string(buffer, 0, read), maxInnerTags);
    }

    public static XmlPreviewModel BuildFromContent(string content, int maxInnerTags = 3)
    {
        if (string.IsNullOrWhiteSpace(content))
        {
            return new XmlPreviewModel(
                IsEmpty: true,
                Lines: [new XmlPreviewLine("<!-- empty -->", 0, XmlPreviewLineKind.Comment, 0)]);
        }

        var (hasXmlDeclaration, tags) = ScanTags(content);
        if (tags.Count == 0)
        {
            var fallback = new List<XmlPreviewLine>();
            if (hasXmlDeclaration)
            {
                fallback.Add(new XmlPreviewLine("<?xml ?>", 0, XmlPreviewLineKind.Declaration, 0));
            }

            fallback.Add(new XmlPreviewLine("<!-- no tags -->", 0, XmlPreviewLineKind.Comment, 0));
            return new XmlPreviewModel(IsEmpty: true, Lines: fallback);
        }

        var root = tags[0];
        var innerCandidates = DeduplicateInnerTags(tags, root.Name);

        if (innerCandidates.Count == 0)
        {
            var clampedRoot = ClampTagName(root.Name, AbsoluteMaxSingleTagLength);
            if (root.SelfClosing)
            {
                return new XmlPreviewModel(
                    IsEmpty: false,
                    Lines: [new XmlPreviewLine(clampedRoot, 0, XmlPreviewLineKind.SelfClosingTag, 0)]);
            }

            return new XmlPreviewModel(
                IsEmpty: false,
                Lines:
                [
                    new XmlPreviewLine(clampedRoot, 0, XmlPreviewLineKind.OpenTag, 0),
                    new XmlPreviewLine(clampedRoot, 0, XmlPreviewLineKind.CloseTag, 0)
                ]);
        }

        var clampedLimit = Math.Clamp(maxInnerTags, 1, 3);
        var sampled = SampleDeterministically(innerCandidates, clampedLimit, ComputeSeed(root.Name, content.Length, innerCandidates));

        var lines = new List<XmlPreviewLine>
        {
            new(ClampTagName(root.Name, AbsoluteMaxTagLength), 0, XmlPreviewLineKind.OpenTag, 0)
        };

        for (var i = 0; i < sampled.Count; i++)
        {
            var tag = sampled[i];
            var indent = Math.Clamp(tag.Depth, 1, 2);
            var maxLen = indent == 2 ? AbsoluteMaxTagLength - 2 : AbsoluteMaxTagLength;
            lines.Add(new XmlPreviewLine(
                ClampTagName(tag.Name, maxLen),
                indent,
                tag.SelfClosing ? XmlPreviewLineKind.SelfClosingTag : XmlPreviewLineKind.OpenTag,
                i + 1));
        }

        lines.Add(new XmlPreviewLine(
            ClampTagName(root.Name, AbsoluteMaxTagLength),
            0,
            XmlPreviewLineKind.CloseTag,
            0));

        return new XmlPreviewModel(IsEmpty: false, Lines: lines);
    }

    internal static string ClampTagName(string tagName, int maxLength)
    {
        var normalized = NormalizeNamespacePrefix(tagName, maxLength);
        if (normalized.Length <= maxLength)
        {
            return normalized;
        }

        var keep = Math.Max(3, maxLength - 1);
        return string.Concat(normalized.AsSpan(0, keep), "…");
    }

    private static string NormalizeNamespacePrefix(string tagName, int targetMax)
    {
        if (tagName.Length <= targetMax)
        {
            return tagName;
        }

        var colonIndex = tagName.IndexOf(':');
        if (colonIndex > 0 && colonIndex + 1 < tagName.Length)
        {
            return tagName[(colonIndex + 1)..];
        }

        return tagName;
    }

    private static (bool HasDeclaration, List<DiscoveredTag> Tags) ScanTags(string content)
    {
        var tags = new List<DiscoveredTag>(64);
        var hasDeclaration = false;
        var depth = 0;
        var i = 0;
        var len = content.Length;

        while (i < len)
        {
            var lt = content.IndexOf('<', i);
            if (lt < 0 || lt + 1 >= len)
            {
                break;
            }

            // Processing instruction: <?xml ...?>
            if (content[lt + 1] == '?')
            {
                if (lt + 5 <= len && content.AsSpan(lt, 5).Equals("<?xml", StringComparison.OrdinalIgnoreCase))
                {
                    hasDeclaration = true;
                }

                var endPi = content.IndexOf("?>", lt + 2, StringComparison.Ordinal);
                i = endPi >= 0 ? endPi + 2 : len;
                continue;
            }

            // Comment, CDATA, DOCTYPE: <!-- ... -->, <![CDATA[ ... ]]>, <! ... >
            if (content[lt + 1] == '!')
            {
                if (lt + 4 <= len && content.AsSpan(lt, 4).Equals("<!--", StringComparison.Ordinal))
                {
                    var endComment = content.IndexOf("-->", lt + 4, StringComparison.Ordinal);
                    i = endComment >= 0 ? endComment + 3 : len;
                }
                else if (lt + 9 <= len && content.AsSpan(lt, 9).Equals("<![CDATA[", StringComparison.Ordinal))
                {
                    var endCdata = content.IndexOf("]]>", lt + 9, StringComparison.Ordinal);
                    i = endCdata >= 0 ? endCdata + 3 : len;
                }
                else
                {
                    var endDecl = content.IndexOf('>', lt + 2);
                    i = endDecl >= 0 ? endDecl + 1 : len;
                }

                continue;
            }

            // Closing tag: </name>
            if (content[lt + 1] == '/')
            {
                var endClose = content.IndexOf('>', lt + 2);
                if (depth > 0)
                {
                    depth--;
                }

                i = endClose >= 0 ? endClose + 1 : len;
                continue;
            }

            // Opening or self-closing tag: <name ...>
            var nameStart = lt + 1;
            if (!IsTagNameStart(content[nameStart]))
            {
                i = lt + 1;
                continue;
            }

            var nameEnd = nameStart + 1;
            while (nameEnd < len && IsTagNameChar(content[nameEnd]))
            {
                nameEnd++;
            }

            var tagName = content[nameStart..nameEnd];
            var tagClose = FindTagClose(content, nameEnd);
            if (tagClose < 0)
            {
                // Truncated opening tag near buffer end: still record the tag name if complete
                if (nameEnd < len)
                {
                    tags.Add(new DiscoveredTag(tagName, depth, SelfClosing: false, Order: tags.Count));
                }
                break;
            }

            var selfClosing = tagClose > lt && content[tagClose - 1] == '/';
            tags.Add(new DiscoveredTag(tagName, depth, selfClosing, Order: tags.Count));

            if (!selfClosing)
            {
                depth++;
            }

            i = tagClose + 1;
        }

        return (hasDeclaration, tags);
    }

    private static int FindTagClose(string content, int startIndex)
    {
        char quote = '\0';
        for (var i = startIndex; i < content.Length; i++)
        {
            var c = content[i];
            if (quote != '\0')
            {
                if (c == quote)
                {
                    quote = '\0';
                }
                continue;
            }

            if (c is '"' or '\'')
            {
                quote = c;
                continue;
            }

            if (c == '>')
            {
                return i;
            }

            if (c == '<')
            {
                return -1;
            }
        }

        return -1;
    }

    private static List<DiscoveredTag> DeduplicateInnerTags(List<DiscoveredTag> tags, string rootName)
    {
        var seen = new HashSet<string>(StringComparer.Ordinal) { rootName };
        var result = new List<DiscoveredTag>();

        for (var i = 1; i < tags.Count; i++)
        {
            var tag = tags[i];
            if (seen.Add(tag.Name))
            {
                result.Add(tag);
            }
        }

        return result;
    }

    private static List<DiscoveredTag> SampleDeterministically(
        List<DiscoveredTag> candidates,
        int count,
        int seed)
    {
        if (candidates.Count <= count)
        {
            return candidates;
        }

        // Prefer concise, readable tag names when plenty of candidates exist
        var preferred = candidates
            .Where(t => NormalizeNamespacePrefix(t.Name, PreferredMaxTagLength).Length <= PreferredMaxTagLength)
            .ToList();
        var pool = preferred.Count >= count ? preferred : candidates;

        var indices = Enumerable.Range(0, pool.Count).ToList();
        var rng = new Random(seed);
        for (var i = indices.Count - 1; i > 0; i--)
        {
            var j = rng.Next(i + 1);
            (indices[i], indices[j]) = (indices[j], indices[i]);
        }

        return indices
            .Take(count)
            .Select(idx => pool[idx])
            .OrderBy(t => t.Order)
            .ToList();
    }

    private static int ComputeSeed(string rootName, int contentLength, List<DiscoveredTag> candidates)
    {
        unchecked
        {
            var hash = (int)2166136261;
            hash = (hash ^ contentLength) * 16777619;
            foreach (var ch in rootName)
            {
                hash = (hash ^ ch) * 16777619;
            }

            var limit = Math.Min(candidates.Count, 24);
            for (var i = 0; i < limit; i++)
            {
                foreach (var ch in candidates[i].Name)
                {
                    hash = (hash ^ ch) * 16777619;
                }
            }

            return hash;
        }
    }

    private static bool IsTagNameStart(char c) =>
        char.IsLetter(c) || c is '_' or ':';

    private static bool IsTagNameChar(char c) =>
        char.IsLetterOrDigit(c) || c is '_' or ':' or '-' or '.';
}
