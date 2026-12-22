#include "../firmware/rx_diag.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    assert(diag_video("cb video data: uid 123") == DIAG_CALLBACK);
    assert(diag_video("not register video handler") == DIAG_NO_HANDLER);
    assert(diag_video("uid=1 deliver frame_seq=2") == DIAG_DELIVER);
    assert(diag_video("Generic padding error!") == DIAG_FORMAT);
    assert(diag_video("not complete video frame") == DIAG_INCOMPLETE);
    assert(diag_video("rtm user string") == DIAG_OTHER);
    assert(diag_video(NULL) == DIAG_OTHER);
    puts("PASS aggregate-only video diagnostics");
}
