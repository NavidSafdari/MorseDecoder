#include "morse.h"

int main(void) {
    struct coder_decoder app;
    cd_init(&app);

    /* Part 2 requirement: do NOT auto-load a dictionary.
       User must call: load_dictionary dict.txt
    */

    return menu(&app);
}
