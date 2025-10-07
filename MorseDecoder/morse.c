#define _CRT_SECURE_NO_WARNINGS

#include "morse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ================= Utilities & error handling ================= */

static void set_error(struct coder_decoder* cd, int code, const char* msg) {
	cd->error_code = code;
	snprintf(cd->error_msg, sizeof(cd->error_msg), "ERROR: %s", msg ? msg : "unknown");
}

static void clear_error(struct coder_decoder* cd) {
	cd->error_code = 0;
	cd->error_msg[0] = '\0';
}

void cd_init(struct coder_decoder* cd) {
	cd->dict.dictionaryId = 0;
	cd->dict.size = 0;
	cd->dict.symbols = NULL;
	cd->dict.codes = NULL;
	cd->current_dictionary_id = 0;
	cd->cipher_enabled = 0;
	cd->caesar_shift = 3;
	clear_error(cd);
}

void dict_free(struct dictionary* d) {
	if (!d) return;
	if (d->codes) {
		for (int i = 0; i < d->size; ++i) {
			free(d->codes[i]);
		}
		free(d->codes);
	}
	free(d->symbols);
	d->symbols = NULL;
	d->codes = NULL;
	d->size = 0;
}

/* Find index of a symbol, or -1. Requires symbol already normalized to lowercase. */
static int dict_index_of_symbol(const struct dictionary* d, char c) {
	for (int i = 0; i < d->size; ++i)
		if (d->symbols[i] == c) return i;
	return -1;
}

/* Find index of a morse code token, or -1. */
static int dict_index_of_morse(const struct dictionary* d, const char* token) {
	for (int i = 0; i < d->size; ++i)
		if (strcmp(d->codes[i], token) == 0) return i;
	return -1;
}

/* Caesar shift helpers: shift letters (a-z) and digits (0-9); keep spaces; ignore others. */
static char caesar_shift_char(char c, int shift) {
	if (c >= 'a' && c <= 'z') {
		int base = 'a';
		int off = (c - base + (shift % 26) + 26) % 26;
		return (char)(base + off);
	}
	if (c >= '0' && c <= '9') {
		int base = '0';
		int off = (c - base + (shift % 10) + 10) % 10;
		return (char)(base + off);
	}
	return c; /* spaces & others unchanged */
}

/* ================= Dictionary loading ================= */

/* Trims trailing newline and spaces in place. */
static void rstrip(char* s) {
	size_t n = strlen(s);
	while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t'))
		s[--n] = '\0';
}

/* Loads "<symbol><space><code>" lines. Ignores blank lines. */
int load_dictionary(struct coder_decoder* cd, const char* path) {
	clear_error(cd);

	FILE* fp = fopen(path, "r");
	if (!fp) {
		set_error(cd, 1, "cannot open dictionary file");
		return cd->error_code;
	}

	/* First pass: count valid lines */
	char line[256];
	int count = 0;
	while (fgets(line, sizeof line, fp)) {
		rstrip(line);
		if (line[0] == '\0') continue;
		/* minimal parse check: need at least "x y" */
		char sym = 0; char code[64];
		if (sscanf(line, " %c %63s", &sym, code) == 2) {
			/* Accept only a-z or 0-9 symbol */
			if ((sym >= 'A' && sym <= 'Z')) sym = (char)tolower(sym);
			if ((sym >= 'a' && sym <= 'z') || (sym >= '0' && sym <= '9')) {
				count++;
			}
		}
	}
	if (count == 0) {
		fclose(fp);
		set_error(cd, 2, "no valid entries in dictionary file");
		return cd->error_code;
	}

	/* Allocate arrays */
	char* symbols = (char*)malloc((size_t)count * sizeof(char));
	char** codes = (char**)calloc((size_t)count, sizeof(char*));
	if (!symbols || !codes) {
		fclose(fp);
		free(symbols); free(codes);
		set_error(cd, 3, "out of memory");
		return cd->error_code;
	}

	/* Second pass: fill arrays */
	rewind(fp);
	int i = 0;
	while (fgets(line, sizeof line, fp)) {
		rstrip(line);
		if (line[0] == '\0') continue;

		char sym = 0; char code[64];
		if (sscanf(line, " %c %63s", &sym, code) != 2) continue;

		if ((sym >= 'A' && sym <= 'Z')) sym = (char)tolower(sym);
		if (!((sym >= 'a' && sym <= 'z') || (sym >= '0' && sym <= '9'))) continue;

		/* Validate code contains only '.' and '-' */
		int ok = 1;
		for (size_t k = 0; code[k]; ++k) {
			if (!(code[k] == '.' || code[k] == '-')) { ok = 0; break; }
		}
		if (!ok) continue;

		/* Prevent duplicates */
		int existing = 0;
		for (int j = 0; j < i; ++j) {
			if (symbols[j] == sym) { existing = 1; break; }
		}
		if (existing) continue;

		symbols[i] = sym;
		codes[i] = (char*)malloc(strlen(code) + 1);
		if (!codes[i]) { ok = 0; break; }
		strcpy(codes[i], code);
		++i;
	}
	fclose(fp);

	if (i == 0) {
		free(symbols);
		free(codes);
		set_error(cd, 4, "no valid entries loaded from dictionary");
		return cd->error_code;
	}

	/* Replace existing dictionary */
	dict_free(&cd->dict);
	cd->dict.symbols = symbols;
	cd->dict.codes = codes;
	cd->dict.size = i;
	cd->dict.dictionaryId = ++cd->current_dictionary_id;

	clear_error(cd);
	return 0;
}

/* ================= Encoding / Decoding (file I/O) ================= */

/* Writes one letter’s morse code; handles spacing logic (single space between letters). */
static int write_morse_letter(FILE* out, const char* code, int* first_in_word) {
	if (!*first_in_word) fputc(' ', out);
	fputs(code, out);
	*first_in_word = 0;
	return 0;
}

/* code input.txt output.txt */
int encode_file(struct coder_decoder* cd, const char* input_path, const char* output_path) {
	clear_error(cd);
	if (cd->dict.size == 0) {
		set_error(cd, 10, "no dictionary loaded");
		return cd->error_code;
	}
	FILE* in = fopen(input_path, "r");
	if (!in) { set_error(cd, 11, "cannot open input file"); return cd->error_code; }
	FILE* out = fopen(output_path, "w");
	if (!out) { fclose(in); set_error(cd, 12, "cannot open output file"); return cd->error_code; }

	int c, first_in_word = 1;
	while ((c = fgetc(in)) != EOF) {
		if (c == '\r') continue; /* normalize newlines */
		if (c == '\n') {
			/* end of line -> we can just emit newline to keep paragraphs */
			fputc('\n', out);
			first_in_word = 1;
			continue;
		}
		if (c == ' ') {
			/* word boundary: double space */
			fputs("  ", out);
			first_in_word = 1;
			continue;
		}

		c = tolower(c);
		if (cd->cipher_enabled) c = caesar_shift_char((char)c, cd->caesar_shift);

		if (!(isalnum(c))) {
			/* skip or error; spec: only letters/digits allowed for encoding */
			fclose(in); fclose(out);
			set_error(cd, 13, "encoding input contains unsupported characters");
			return cd->error_code;
		}

		int idx = dict_index_of_symbol(&cd->dict, (char)c);
		if (idx < 0) {
			fclose(in); fclose(out);
			set_error(cd, 14, "character not found in dictionary");
			return cd->error_code;
		}

		write_morse_letter(out, cd->dict.codes[idx], &first_in_word);
	}

	fclose(in); fclose(out);
	return 0;
}

/* decode input.txt output.txt */
int decode_file(struct coder_decoder* cd, const char* input_path, const char* output_path) {
	clear_error(cd);
	if (cd->dict.size == 0) {
		set_error(cd, 20, "no dictionary loaded");
		return cd->error_code;
	}
	FILE* in = fopen(input_path, "r");
	if (!in) { set_error(cd, 21, "cannot open input file"); return cd->error_code; }
	FILE* out = fopen(output_path, "w");
	if (!out) { fclose(in); set_error(cd, 22, "cannot open output file"); return cd->error_code; }

	char token[16]; int tlen = 0;
	int space_run = 0;
	int c;

	while ((c = fgetc(in)) != EOF) {
		if (c == '\r') continue;
		if (c == '.' || c == '-') {
			if (tlen < (int)sizeof(token) - 1) token[tlen++] = (char)c;
			space_run = 0;
			continue;
		}
		if (c == ' ' || c == '\n' || c == '\t') {
			/* letter boundary: flush token if any */
			if (tlen > 0) {
				token[tlen] = '\0';
				int idx = dict_index_of_morse(&cd->dict, token);
				if (idx < 0) {
					fclose(in); fclose(out);
					set_error(cd, 23, "unknown Morse token in input");
					return cd->error_code;
				}
				char decoded = cd->dict.symbols[idx];
				if (cd->cipher_enabled) decoded = caesar_shift_char(decoded, -cd->caesar_shift);
				fputc(decoded, out);
				tlen = 0;
			}
			if (c == ' ') {
				space_run++;
				if (space_run == 2) {
					fputc(' ', out); /* word boundary */
				}
				continue;
			}
			if (c == '\n') {
				/* new line -> reset word spacing and write newline */
				space_run = 0;
				fputc('\n', out);
			}
			continue;
		}

		/* invalid character */
		fclose(in); fclose(out);
		set_error(cd, 24, "decode input contains invalid characters");
		return cd->error_code;
	}

	/* flush last token at EOF */
	if (tlen > 0) {
		token[tlen] = '\0';
		int idx = dict_index_of_morse(&cd->dict, token);
		if (idx < 0) {
			fclose(in); fclose(out);
			set_error(cd, 25, "unknown Morse token at end of file");
			return cd->error_code;
		}
		char decoded = cd->dict.symbols[idx];
		if (cd->cipher_enabled) decoded = caesar_shift_char(decoded, -cd->caesar_shift);
		fputc(decoded, out);
	}

	fclose(in); fclose(out);
	return 0;
}

/* ================= Commands ================= */

void command_help(void) {
	puts("Commands:");
	puts("  help");
	puts("  code    <input.txt> <output.txt>  - encode text file to Morse");
	puts("  decode  <input.txt> <output.txt>  - decode Morse file to text");
	puts("  search                            - lookup a single symbol");
	puts("  show                              - show dictionary table");
	puts("  load_dictionary <dict.txt>        - load dictionary file");
	puts("  cipher_on                         - enable Caesar cipher (shift=3)");
	puts("  cipher_off                        - disable Caesar cipher");
	puts("  exit                              - exit program");
}

int command_search(struct coder_decoder* cd) {
	if (cd->dict.size == 0) {
		puts("ERROR: no dictionary loaded.");
		return -1;
	}
	for (;;) {
		char buf[64];
		printf("Enter a single symbol (a-z, 0-9): ");
		if (!fgets(buf, sizeof buf, stdin)) {
			puts("ERROR: input error.");
			return -1;
		}
		char c = 0;
		for (int i = 0; buf[i]; ++i) if (!isspace((unsigned char)buf[i])) { c = buf[i]; break; }
		if (!c) { puts("ERROR: no symbol entered. Try again."); continue; }
		c = (char)tolower((unsigned char)c);
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) { puts("ERROR: only a-z or 0-9."); continue; }

		int idx = dict_index_of_symbol(&cd->dict, c);
		if (idx < 0) { puts("ERROR: symbol not found in dictionary."); continue; }
		printf("%c -> %s\n", cd->dict.symbols[idx], cd->dict.codes[idx]);
		return 0;
	}
}

void command_show(const struct coder_decoder* cd) {
	if (cd->dict.size == 0) {
		puts("ERROR: no dictionary loaded.");
		return;
	}
	printf("Dictionary ID: %d, entries: %d\n", cd->dict.dictionaryId, cd->dict.size);
	puts("-----------------------------------------");
	for (int i = 0; i < cd->dict.size; ++i) {
		printf("%c : %-6s", cd->dict.symbols[i], cd->dict.codes[i]);
		if ((i % 3) == 2 || i == cd->dict.size - 1) putchar('\n');
		else printf("   ");
	}
}

void cipher_on(struct coder_decoder* cd) { cd->cipher_enabled = 1; puts("Cipher: ON (Caesar shift=3)"); }
void cipher_off(struct coder_decoder* cd) { cd->cipher_enabled = 0; puts("Cipher: OFF"); }

/* ================= Menu (command loop) ================= */

static void tolower_str(char* s) { for (; *s; ++s) *s = (char)tolower((unsigned char)*s); }

/* Split into up to 3 tokens: cmd arg1 arg2 (space-delimited). */
static int parse_three(char* line, char** a, char** b, char** c) {
	*a = *b = *c = NULL;
	char* p = line;
	while (*p && isspace((unsigned char)*p)) ++p;
	if (!*p) return 0;
	*a = p;
	while (*p && !isspace((unsigned char)*p)) ++p;
	if (*p) *p++ = '\0';
	while (*p && isspace((unsigned char)*p)) ++p;
	if (!*p) return 1;
	*b = p;
	while (*p && !isspace((unsigned char)*p)) ++p;
	if (*p) *p++ = '\0';
	while (*p && isspace((unsigned char)*p)) ++p;
	if (!*p) return 2;
	*c = p;
	while (*p && !isspace((unsigned char)*p)) ++p;
	*p = '\0';
	return 3;
}

int menu(struct coder_decoder* cd) {
	puts("Morse coder-decoder (Part 2). Type 'help' for commands.");
	for (;;) {
		printf("\n> ");
		char line[512];
		if (!fgets(line, sizeof line, stdin)) {
			puts("ERROR: input error.");
			return 0;
		}
		/* normalize line endings */
		size_t n = strlen(line);
		if (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[n - 1] = '\0';

		char* cmd = 0, * arg1 = 0, * arg2 = 0;
		int ntok = parse_three(line, &cmd, &arg1, &arg2);
		if (ntok == 0) continue;
		tolower_str(cmd);

		if (strcmp(cmd, "help") == 0) {
			command_help();
		}
		else if (strcmp(cmd, "code") == 0) {
			if (ntok < 3) { puts("ERROR: usage: code <input.txt> <output.txt>"); continue; }
			if (encode_file(cd, arg1, arg2) != 0) puts(cd->error_msg);
			else puts("Encoded successfully.");
		}
		else if (strcmp(cmd, "decode") == 0) {
			if (ntok < 3) { puts("ERROR: usage: decode <input.txt> <output.txt>"); continue; }
			if (decode_file(cd, arg1, arg2) != 0) puts(cd->error_msg);
			else puts("Decoded successfully.");
		}
		else if (strcmp(cmd, "search") == 0) {
			command_search(cd);
		}
		else if (strcmp(cmd, "show") == 0) {
			command_show(cd);
		}
		else if (strcmp(cmd, "load_dictionary") == 0) {
			if (ntok < 2) { puts("ERROR: usage: load_dictionary <dict.txt>"); continue; }
			if (load_dictionary(cd, arg1) != 0) puts(cd->error_msg);
			else printf("Dictionary loaded. ID=%d, entries=%d\n", cd->dict.dictionaryId, cd->dict.size);
		}
		else if (strcmp(cmd, "cipher_on") == 0) {
			cipher_on(cd);
		}
		else if (strcmp(cmd, "cipher_off") == 0) {
			cipher_off(cd);
		}
		else if (strcmp(cmd, "exit") == 0) {
			puts("Bye!");
			return 0;
		}
		else {
			puts("ERROR: unsupported command. Type 'help' to see options.");
		}
	}
}
