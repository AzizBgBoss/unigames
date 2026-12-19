# Telnet

A small Telnet client for Unilang's 128×64 monochrome display. The terminal
uses a 32×10 character grid with the built-in 4×6 font.

## Build and run

From the Unilang repository root:

```sh
python compiler.py ../unigames/telnet/telnet.c -o ../unigames/telnet/telnet.ulc -Os
C-interpreter/main ../unigames/telnet/telnet.ulc --net
```

The desktop interpreter needs `--net` to enable TCP networking. The connect
screen starts with `127.0.0.1:23`; use Start to connect. The entry accepts a
host name or IP address, optionally followed by `:port`.

## Controls

The main screen lists up to eight saved connections and an Add connection
entry. Use Up/Down to select one, A to connect or start adding an address, and
B to edit the selected address. Addresses can be up to 32 characters; the
entry field scrolls as the cursor moves. Press Start to save and connect, or
Select to cancel an edit. The on-screen editor wraps across its rows and
columns. Shift changes letter case and number-row symbols.

In terminal mode, the arrows send cursor sequences, A sends Enter, B sends
Escape, Select opens the on-screen keyboard, and Start closes the connection.
Use the arrows and A to select keys on the overlay. Up/Down also move between
the character keys and the two rows of bottom buttons. The second button row
includes Home, End, Page Up, Page Down, and F1–F4. Shift, Ctrl, and Alt stay
active until toggled again; Alt prefixes typed bytes with Escape. The symbol
page includes Space, Tab, Escape, Backspace, and Enter. Select the MACRO button
to open saved macros; choose one to send it, or choose Add macro to create one.
Use Up/Down to browse and Left/Right to page through the list. While editing,
A adds the selected key, Enter adds a carriage return, B deletes the last byte,
Select cancels, and Start saves. Macros hold up to 128 bytes each, with up to
64 macros saved in the app's `.uls` file.

## Terminal support

The client negotiates terminal type (`VT100`) and window size (`32×10`),
accepts server Echo and Suppress Go Ahead, and refuses unsupported Telnet
options. It handles CR, LF, Backspace, Tab, scrolling, common ANSI cursor and
erase commands, line and character insertion/deletion, save/restore cursor,
and inverse SGR. Other colors and text styles are ignored. Bytes outside
printable ASCII display as `?`.
