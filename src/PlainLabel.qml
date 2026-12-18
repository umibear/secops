import QtQuick
import QtQuick.Controls

// Text that came from the network. It is shown as the characters it is, and
// never read as markup, whatever a feed puts in a title.
Label {
    textFormat: Text.PlainText
    elide: Text.ElideRight
}
