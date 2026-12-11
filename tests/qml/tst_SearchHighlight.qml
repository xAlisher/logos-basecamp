import QtQuick
import QtTest

import "../../src/Basecamp/Shell/SearchHighlight.js" as Highlight

// What home's search marks in a result (#46): the start of each word a query
// word begins, everything else escaped, so an app's text is never markup.
TestCase {
    name: "SearchHighlight"

    function test_marks_word_starts_only() {
        compare(Highlight.mark("LEZ Wallet", "wal", "#ff0000"),
                "LEZ <font color=\"#ff0000\">Wal</font>let")
        compare(Highlight.mark("LEZ Wallet", "allet", "#ff0000"), "LEZ Wallet")
        compare(Highlight.mark("LEZ Wallet", "lez wa", "#ff0000"),
                "<font color=\"#ff0000\">LEZ</font> <font color=\"#ff0000\">Wa</font>llet")
    }

    function test_app_text_is_escaped() {
        compare(Highlight.mark("<b>Bold</b> & co", "bo", "#00ff00"),
                "&lt;b&gt;<font color=\"#00ff00\">Bold</font>&lt;/b&gt; &amp; co")
        compare(Highlight.mark("<i>x</i>", "", "#00ff00"), "&lt;i&gt;x&lt;/i&gt;")
    }

    function test_a_bad_colour_marks_nothing() {
        compare(Highlight.mark("Wallet", "wal", "red\"><img"), "Wallet")
    }
}
