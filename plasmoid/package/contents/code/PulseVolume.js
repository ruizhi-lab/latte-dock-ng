// SPDX-License-Identifier: GPL-2.0-or-later

.pragma library

// The PulseAudio stream protocol uses PA_VOLUME_MUTED and PA_VOLUME_NORM
// across Plasma versions, even when the QML singleton changes.
const muted = 0;
const normal = 65536;
