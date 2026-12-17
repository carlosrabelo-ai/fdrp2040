#include "pico/stdlib.h"

int main(void)
{
    /* Minimal firmware stub; USB HID and CTAPHID land in later tasks. */
    for (;;) {
        tight_loop_contents();
    }
}
