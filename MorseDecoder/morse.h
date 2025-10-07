#ifndef MORSE_H
#define MORSE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>

    /* ========== Data types ========== */

    /* Dynamic dictionary: mapping symbols -> Morse strings. */
    struct dictionary {
        int   dictionaryId;  /* set by loader; e.g., increment per load */
        int   size;          /* number of entries */
        char* symbols;       /* array length == size (e.g., 'a'..'z','0'..'9') */
        char** codes;        /* array length == size; each is a null-terminated string (".-" etc.) */
    };

    /* App/context: active dictionary + state (cipher, errors). */
    struct coder_decoder {
        struct dictionary dict;     /* OWNED dictionary memory */
        int current_dictionary_id;
        int cipher_enabled;         /* 0=off, 1=on */
        int caesar_shift;           /* default 3 */
        int error_code;             /* last error code (0=ok) */
        char error_msg[256];        /* last error message (prefixed with "ERROR:" when set) */
    };

    /* ========== API ========== */

    /** Initializes context (empty dict, cipher off, shift=3). */
    void cd_init(struct coder_decoder* cd);

    /** Frees any dynamic memory owned by cd->dict. */
    void dict_free(struct dictionary* d);

    /** Loads dictionary from file path. Format: "<symbol><space><code>".
     *  On success, replaces cd->dict; sets cd->current_dictionary_id++.
     *  Returns 0 on success, nonzero on error (cd->error_msg set with "ERROR: ...").
     */
    int load_dictionary(struct coder_decoder* cd, const char* path);

    /** Encodes text file -> morse file using current dict.
     *  Encoding rules: single space between letters, double spaces between words.
     *  If cd->cipher_enabled, apply Caesar shift to plaintext (before encoding).
     */
    int encode_file(struct coder_decoder* cd, const char* input_path, const char* output_path);

    /** Decodes morse file -> text file using current dict.
     *  Decoding rules: single space between letters, double spaces between words.
     *  If cd->cipher_enabled, apply inverse Caesar shift to decoded text (before writing).
     */
    int decode_file(struct coder_decoder* cd, const char* input_path, const char* output_path);

    /** Looks up a single symbol and prints its morse code to stdout. */
    int command_search(struct coder_decoder* cd);

    /** Prints the active dictionary as a table to stdout. */
    void command_show(const struct coder_decoder* cd);

    /** Prints help text. */
    void command_help(void);

    /** Toggles cipher on/off. */
    void cipher_on(struct coder_decoder* cd);
    void cipher_off(struct coder_decoder* cd);

    /** Main menu loop: parses commands and dispatches. Returns 0 on exit. */
    int menu(struct coder_decoder* cd);

#ifdef __cplusplus
}
#endif
#endif /* MORSE_H */
