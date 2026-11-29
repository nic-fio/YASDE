package it.yasde;

/**
 * Tabella fissa codice Android (KeyEvent.KEYCODE_*) -> posizione fisica del tasto (codice Linux KEY_* di
 * linux/input-event-codes.h, lo «scancode» di Android), per una tastiera US. Serve quando il PC non manda la
 * posizione (0) e per i tasti generati da TESTO e INDIETRO (docs/protocollo.md §2.4). Senza Android: si prova
 * sulla JVM. I valori Android sono numeri propri (Iniettore controlla all'avvio che coincidano con KeyEvent).
 * Un codice non in tabella da' 0 (= nessuna posizione).
 */
final class TastiLinux {
    /** Valori Android usati: soli numeri, controllati contro KeyEvent da Iniettore. */
    static final int A_BACK = 4, A_0 = 7, A_9 = 16, A_DPAD_UP = 19, A_DPAD_DOWN = 20, A_DPAD_LEFT = 21, A_DPAD_RIGHT = 22,
            A_A = 29, A_Z = 54, A_COMMA = 55, A_PERIOD = 56, A_ALT_LEFT = 57, A_ALT_RIGHT = 58, A_SHIFT_LEFT = 59,
            A_SHIFT_RIGHT = 60, A_TAB = 61, A_SPACE = 62, A_ENTER = 66, A_DEL = 67, A_GRAVE = 68, A_MINUS = 69,
            A_EQUALS = 70, A_LEFT_BRACKET = 71, A_RIGHT_BRACKET = 72, A_BACKSLASH = 73, A_SEMICOLON = 74,
            A_APOSTROPHE = 75, A_SLASH = 76, A_PAGE_UP = 92, A_PAGE_DOWN = 93, A_ESCAPE = 111, A_FORWARD_DEL = 112,
            A_CTRL_LEFT = 113, A_CTRL_RIGHT = 114, A_MOVE_HOME = 122, A_MOVE_END = 123, A_INSERT = 124,
            A_F1 = 131, A_F12 = 142, A_NUMPAD_0 = 144, A_NUMPAD_9 = 153;

    /** Tetto dei codici Linux dei tasti (KEY_MAX di input-event-codes.h): valori oltre non sono tasti. */
    private static final int KEY_MAX = 0x2ff;

    private static final int[] TABELLA = new int[A_NUMPAD_9 + 1];

    private static void metti(int android, int linux) {
        TABELLA[android] = linux;
    }

    static {
        // Cifre: KEY_1..KEY_9 = 2..10, KEY_0 = 11.
        metti(A_0, 11);
        for (int i = 1; i <= 9; i++) metti(A_0 + i, 1 + i);
        // Lettere nell'ordine fisico della tastiera US (non alfabetico): Q W E R T Y U I O P = 16..25,
        // A S D F G H J K L = 30..38, Z X C V B N M = 44..50.
        String riga = "QWERTYUIOP", media = "ASDFGHJKL", bassa = "ZXCVBNM";
        for (int i = 0; i < riga.length(); i++) metti(A_A + (riga.charAt(i) - 'A'), 16 + i);
        for (int i = 0; i < media.length(); i++) metti(A_A + (media.charAt(i) - 'A'), 30 + i);
        for (int i = 0; i < bassa.length(); i++) metti(A_A + (bassa.charAt(i) - 'A'), 44 + i);
        metti(A_ESCAPE, 1);
        metti(A_MINUS, 12);
        metti(A_EQUALS, 13);
        metti(A_DEL, 14); // KEYCODE_DEL e' il Backspace
        metti(A_TAB, 15);
        metti(A_LEFT_BRACKET, 26);
        metti(A_RIGHT_BRACKET, 27);
        metti(A_ENTER, 28);
        metti(A_CTRL_LEFT, 29);
        metti(A_SEMICOLON, 39);
        metti(A_APOSTROPHE, 40);
        metti(A_GRAVE, 41);
        metti(A_SHIFT_LEFT, 42);
        metti(A_BACKSLASH, 43);
        metti(A_COMMA, 51);
        metti(A_PERIOD, 52);
        metti(A_SLASH, 53);
        metti(A_SHIFT_RIGHT, 54);
        metti(A_ALT_LEFT, 56);
        metti(A_SPACE, 57);
        // F1..F10 = 59..68, F11 = 87, F12 = 88.
        for (int i = 0; i < 10; i++) metti(A_F1 + i, 59 + i);
        metti(A_F1 + 10, 87);
        metti(A_F12, 88);
        // Tastierino: KP7 8 9 = 71..73, KP4 5 6 = 75..77, KP1 2 3 = 79..81, KP0 = 82.
        metti(A_NUMPAD_0, 82);
        for (int i = 0; i < 3; i++) {
            metti(A_NUMPAD_0 + 7 + i, 71 + i);
            metti(A_NUMPAD_0 + 4 + i, 75 + i);
            metti(A_NUMPAD_0 + 1 + i, 79 + i);
        }
        metti(A_CTRL_RIGHT, 97);
        metti(A_ALT_RIGHT, 100);
        metti(A_MOVE_HOME, 102);
        metti(A_DPAD_UP, 103);
        metti(A_PAGE_UP, 104);
        metti(A_DPAD_LEFT, 105);
        metti(A_DPAD_RIGHT, 106);
        metti(A_MOVE_END, 107);
        metti(A_DPAD_DOWN, 108);
        metti(A_PAGE_DOWN, 109);
        metti(A_INSERT, 110);
        metti(A_FORWARD_DEL, 111);
        metti(A_BACK, 158); // KEY_BACK: serve a INDIETRO
    }

    private TastiLinux() {}

    /** Posizione fisica (codice Linux) del codice Android; 0 se non in tabella. */
    static int scancode(int codiceAndroid) {
        return codiceAndroid > 0 && codiceAndroid < TABELLA.length ? TABELLA[codiceAndroid] : 0;
    }

    /** Una posizione mandata dal PC e' usabile solo se e' un codice di tasto Linux (1..KEY_MAX); 0 = non nota. */
    static boolean valido(int posizione) {
        return posizione > 0 && posizione <= KEY_MAX;
    }
}
