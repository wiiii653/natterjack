// A virtual MIDI controller for the optional Linux desktop regression. Each
// line on standard input, "channel controller value", sends one message.
#include <alsa/asoundlib.h>
#include <stdio.h>
int main(void) {
    snd_seq_t *seq = NULL;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) return 1;
    snd_seq_set_client_name(seq, "Natterjack knob");
    const int port = snd_seq_create_simple_port(seq, "Natterjack knob",
        SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ, SND_SEQ_PORT_TYPE_APPLICATION);
    if (port < 0) return 2;
    int channel, controller, value;
    while (scanf("%d %d %d", &channel, &controller, &value) == 3) {
        snd_seq_event_t e;
        snd_seq_ev_clear(&e);
        snd_seq_ev_set_source(&e, port);
        snd_seq_ev_set_subs(&e);
        snd_seq_ev_set_direct(&e);
        snd_seq_ev_set_controller(&e, channel - 1, controller, value);
        if (snd_seq_event_output_direct(seq, &e) < 0) return 3;
    }
    snd_seq_close(seq);
    return 0;
}
