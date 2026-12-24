# Manuale utente di YASDE: capitolo 8.

from build import c, key, note, p, rif, table, tip, ui, ul, warn


S1 = p("In an app window the mouse is a real mouse for the phone, as on Samsung DeX. The finger on the touchscreen of your PC is still a finger.", lead=True) + table(["You do", "The app gets"], [
    ["Move the pointer over an app, with no button", "A mouse that is passing over: hover effects, tooltips and menus that open on hover work as with a mouse on the phone. YASDE sends this only while the pointer is on the app's own content."],
    ["Left click", "A left mouse click."],
    ["Left button held and moved", "A mouse drag. In a browser this selects text: it does not scroll the page. To scroll use the wheel, the scroll of the touchpad, or your finger on a touchscreen."],
    ["Right click", "A right mouse click: in Chrome, on a link, it opens the context menu."],
    ["Middle click", "A middle mouse click: in Chrome, on a link, it opens the link in a new tab."],
    [key("Shift") + ", " + key("Ctrl") + " or " + key("Alt") + " held with a click or the wheel", "The click or the scroll arrives with that key held: Shift + click and Ctrl + click work in the apps that use them."],
    ["Mouse wheel or touchpad scroll", "A scroll."],
    [key("Ctrl") + " + wheel up / down", "A zoom in / out at the pointer, like pinching with two fingers. It is meant for apps that do not react to the plain wheel: maps, photos, documents."],
    ["Pinch on a touchpad", "The same zoom."],
    ["A finger on the touchscreen of your PC", "A finger on the phone: a tap, a swipe that scrolls, a long press. This does not change."],
], "«TAB» — The mouse and the finger in an app window") + \
    note("a touchpad counts as a mouse. Only the pointer moving on the app's own content is sent as hover: a move over the title bar, a window border, a window button or the desktop is not sent, and when the pointer leaves the content the app is told that it left. "
         "Moving the pointer does not count as input for the “phone in hand” rule: it does not turn the phone's screen panel off again (" + rif("The physical panel") + "), while a click, a key or the wheel do.", "Hover.") + \
    note("the buttons reach the app only when you press them on the app's own content. A click in the title bar, on a window border or on a window button works on the window, never on the app. Only one button counts at a time: pressing a second button while one is held cancels what you were doing (a touch is cancelled on the phone; a window move or resize is cancelled) and the second button does nothing. The back and forward buttons of the mouse are not sent. A right or middle click also brings the window to the front, like a left click. Hover does not bring a window to the front.", "Other buttons.") + \
    note("for the mouse to work in web pages, keep accessibility services turned off on the phone (Settings › Accessibility › Installed apps). An active accessibility service makes the phone's browser hold back mouse movements instead of passing them to the page. A password manager keeps filling in passwords through Android's Autofill service, which is a separate setting and does not interfere (" + rif("Problems with windows and apps") + ").", "Phone setting: accessibility services.")

S2 = p("The window that has the focus receives the keys, as on a PC: click in it and type. Keys are sent with their physical position on the keyboard, "
       "and Shift, Ctrl and Alt are real keys. A key you hold down stays down in the app until you release it.", lead=True) + \
    table(["What you type", "What the app gets"], [
        ["Letters and digits of a US keyboard", "The key pressed and released, at that position on the keyboard, together with Shift, Ctrl or Alt if you hold them."],
        ["Enter, Tab, Backspace, Delete, Esc, arrows, Home, End, Page Up, Page Down, F1 to F12", "The key, with its position."],
        [key("Shift") + ", " + key("Ctrl") + ", " + key("Alt"), "A real key press while you hold it, and release when you let go. Shortcuts such as Ctrl+C and Ctrl+V are passed to the app."],
        ["Accented letters, characters that a US keyboard does not give at that key, letters of other layouts, dead keys, anything composed with an input method", "Text. Plain ASCII is typed; any other character is sent through the phone's clipboard as a paste (the text stays in the phone's clipboard)."],
        [key("Super") + " (the Windows or logo key)", "Nothing: it is not sent to the apps."],
    ], "«TAB» — Keys and text") + \
    note("this is the limit to know: accented letters and everything outside the US keyboard reach the app as pasted text and not as key presses, so an app or a game that wants real key events does not see them. "
         "The Super key does not arrive in the apps (your PC's desktop usually takes it first).", "Limits.") + \
    table(["Keys", "What they do"], [
        [key("Esc"), "Back, as the " + ui("Back") + " button, unless " + c("esc_indietro") + " is false (" + rif("Settings you can change by hand") + "). If a menu or panel is open, Esc closes that first."],
        [key("F11"), "Full screen for the YASDE window (and back)."],
        [key("Ctrl", "R"), "Rotate the active window."],
        [key("Ctrl", "W"), "Close the active app."],
        [key("Ctrl", "Shift", "C"), "Copy a screenshot of the active window to the clipboard."],
    ], "«TAB» — Keys that YASDE keeps for itself") + \
    p("These keys never reach the phone (Esc only while it acts as Back). In full screen the title bar is hidden: move the pointer to the top edge and a bar with "
      + ui("Exit full screen") + " and the phone menu slides down.")

S3 = p("The PC and the phone share their clipboard, for text only.", lead=True) + ul([
    "Copy text on the PC and paste it in an app, or the reverse: the text travels by itself, with no extra step.",
    "Text copied on the PC while no phone is connected, or while the connection is still starting, is delivered as soon as the clipboard link is ready (only the latest copy). It is dropped if a newer text comes from the phone, or if the PC clipboard changes to something that is not shared.",
    "Pictures and files are not shared this way (use " + rif("Sending files to the phone") + ").",
    "Texts longer than 200,000 bytes are ignored.",
    "A copy that a password manager marks as sensitive never passes between the two, in either direction.",
    "YASDE never writes the copied text in its logs.",
]) + tip("a screenshot copied with " + key("Ctrl", "Shift", "C") + " goes to the PC clipboard as a picture and is not sent to the phone.", "Screenshots.")

CHAPTER = ("Mouse, keyboard and clipboard", [
    ("Mouse and touchpad", S1),
    ("Keyboard", S2),
    ("Shared clipboard", S3),
])
