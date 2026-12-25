#include "../native/events.c"
#include <assert.h>

static HlFolderDialog *pending(void) {
    HlFolderDialog *dialog = calloc(1, sizeof(*dialog));
    assert(dialog);
    atomic_store(&dialog->refs, 2);
    atomic_store(&dialog->ready, false);
    return dialog;
}

int main(void) {
    const char *files[] = { "/dev/example", NULL };
    HlFolderDialog *picked = pending();
    assert(!hl_ui_folder_ready(picked));
    folder_result(picked, files, 0);
    assert(hl_ui_folder_ready(picked));
    assert(SDL_strcmp(hl_ui_folder_path(picked), files[0]) == 0);
    hl_ui_folder_release(picked);

    HlFolderDialog *cancelled = pending();
    folder_result(cancelled, NULL, 0);
    assert(hl_ui_folder_ready(cancelled));
    assert(!hl_ui_folder_path(cancelled)[0]);
    hl_ui_folder_release(cancelled);

    HlFolderDialog *closed = pending();
    hl_ui_folder_release(closed);
    folder_result(closed, files, 0);
    return 0;
}
