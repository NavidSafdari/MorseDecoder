# Morse Coder-Decoder (Part 2)

A C program that encodes and decodes text into [Morse code](https://en.wikipedia.org/wiki/Morse_code), using a dynamically loaded dictionary and optional Caesar-cipher encryption.

---

## 🧰 Features

- Dynamic dictionary loaded from a text file (`dict.txt`)
- Encode text → Morse (`code input.txt output.txt`)
- Decode Morse → text (`decode input.txt output.txt`)
- Search a single symbol (`search`)
- Show the full Morse table (`show`)
- Enable / disable Caesar cipher (`cipher_on`, `cipher_off`)
- Fully interactive menu and error handling

---

## 🧩 File Structure

| File | Description |
|------|--------------|
| `main.c` | Program entry point |
| `morse.c` | Implementation of all functions |
| `morse.h` | Structs and function declarations |
| `dict.txt` | Example Morse dictionary |
| `README.md` | Documentation |

---

## 🧱 Build

### Using GCC / Clang
```bash
gcc main.c morse.c -o morse
