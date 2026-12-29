#ifndef SV_FLOOD_H
#define SV_FLOOD_H

/*
    sv_floodProtect: each client command adds 1 to the client's flood score,
    the score decays by 1 a second, and the client is dropped once the score
    reaches sv_floodProtect: a burst of about sv_floodProtect commands, then
    about one a second on average.

    The score used to be kept as an int, (int)(score + 1 - msec / 1000): with
    commands 1-999 ms apart the sum lies between score and score + 1 and
    truncates back to score, so it neither rose nor decayed. Only commands in
    the same server frame (msec 0) counted. The score is a float now and
    decays continuously.

    Returns the score after a command that arrives msec after the previous one.
*/
static ID_INLINE float SV_FloodScore(float score, int msec) {
    score += 1.0f - (float)msec / 1000.0f;
    if (score < 0.0f) {
        score = 0.0f;
    }
    return score;
}

#endif
