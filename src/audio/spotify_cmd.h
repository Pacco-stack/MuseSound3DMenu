// MuseSound3DBox — spotify_cmd.h
// v0.3.7 (portado da v0.3.4): decisão PURA de Tocar/Pausar do Spotify
// (header-only, sem host, sem captura — para o smoke test cobrir a
// tabela de decisão sem precisar do VISE nem do Windows).
//
// O problema (log v0.3.3, linhas 1314-1336): o usuário apertou "Tocar" 10x
// e TODAS foram recusadas — "media key play nao enviada (Spotify ja esta
// tocando, audio ha 0.0 s)". A causa: o gate antigo recusava o "play"
// quando `flowing == want_playing`, MAS o flag spotify_paused_ (que deixa
// a caixa muda) só virava quando a tecla era de fato enviada. Quando o
// toggle cego VK_MEDIA_PLAY_PAUSE dessincronizava (o "Pausar" do menu
// RESUMIU o Spotify em vez de pausar, ou a tecla foi para outra sessão),
// ficava: Spotify tocando (áudio fluindo) + caixa muda pelo flag — e todo
// "play" era recusado para sempre. Deadlock: a caixa nunca mais soava.
//
// A correção (v0.3.7, portada da v0.3.4) tem duas partes (a decisão aqui é só a segunda):
//   1. O flag da caixa é AUTORITÁRIO e vira ANTES de qualquer gate ou
//      debounce (em on_spotify_cmd, v0.3.7): "play" desmuta na hora, "pause"
//      emudece na hora. A tecla é só o meio de alinhar o Spotify real.
//   2. A tecla só é enviada quando o estado real DIFERE do desejado —
//      com um discriminador fino no caso ambíguo: quando a caixa estava
//      muda por pause do menu, o áudio pode estar "fluindo" só pela cauda
//      de 2 s (pausa real, áudio parou há 0.3-1.7 s) ou de verdade (o
//      toggle foi para o lado errado, áudio chegando AGORA). O
//      discriminador é o frescor: áudio nos últimos 0,25 s = Spotify
//      tocando de verdade -> NÃO manda a tecla (só desmuta); áudio parado
//      há >= 0,25 s = pausa real -> manda a tecla para retomar.
//      (No log v0.3.3 o deadlock é sempre "audio ha 0.0 s" e os casos de
//      pausa real são 0.3/0.6/1.5/1.7 s — o limiar 0,25 s separa os dois.)
//   3. Sem SMTC: Play/Pause ABSOLUTO via Windows SMTC
//      (GlobalSystemMediaTransportControlsSessionManager) foi avaliado e
//      NÃO implementado nesta versão — ver o comentário em on_spotify_cmd:
//      exige WinRT/C++/WinRT + windowsapp.lib, sessão assíncrona por
//      AppUserModelId, e nada disso é compilável nem testável nesta VM
//      (o check g++ com stubs não cobre WinRT); um erro ali trava a
//      thread do jogo. O sensor de áudio da captura (process-loopback só
//      do Spotify) já dá o estado real com a precisão que o gate precisa.
//      SMTC fica para uma fase futura (junto com o nome da faixa do
//      Spotify, que também precisa dele), com ambiente Windows para testar.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace ms3d {

// O que fazer com um comando play/pause do menu.
//   flowing: áudio do Spotify fluindo agora (últimos 2 s).
//   fresh: áudio chegando AGORA (últimos 0,25 s).
//   want_playing: true = Tocar, false = Pausar.
//   was_paused_by_menu: a caixa estava muda por pause do menu (flag).
//   wait_active: há uma espera de play pendente (Spotify iniciando).
//   spotify_running: o processo do Spotify existe.
//   key_age_ms: ms desde a última tecla enviada (debounce 1 s).
enum class SpotifyKeyAction {
    Send,               // manda VK_MEDIA_PLAY_PAUSE
    SkipAlreadyInState, // estado real já é o desejado — não manda a tecla
                        // (um toggle cego inverteria o Spotify); a caixa
                        // já segue o flag, que virou antes da decisão.
    SkipWaiting,        // play durante a espera (Spotify iniciando)
    SkipNotRunning,     // play sem processo do Spotify (abre o app e espera)
    SkipDebounce,       // tecla há < 1 s (só a tecla é comida; o flag virou)
};

inline SpotifyKeyAction decide_spotify_key(bool flowing, bool fresh,
                                           bool want_playing,
                                           bool was_paused_by_menu,
                                           bool wait_active,
                                           bool spotify_running,
                                           long long key_age_ms) {
    if (want_playing && was_paused_by_menu) {
        // Caso ambíguo (o deadlock do log v0.3.3): a caixa estava muda
        // pelo flag. Áudio fresco = Spotify tocando de verdade -> só
        // desmuta, sem tecla. Áudio parado = pausa real -> retoma.
        if (fresh) return SpotifyKeyAction::SkipAlreadyInState;
        if (wait_active) return SpotifyKeyAction::SkipWaiting;
        if (!spotify_running) return SpotifyKeyAction::SkipNotRunning;
        if (key_age_ms < 1000) return SpotifyKeyAction::SkipDebounce;
        return SpotifyKeyAction::Send;
    }
    if (flowing == want_playing) return SpotifyKeyAction::SkipAlreadyInState;
    if (want_playing && wait_active) return SpotifyKeyAction::SkipWaiting;
    if (want_playing && !spotify_running) return SpotifyKeyAction::SkipNotRunning;
    if (key_age_ms < 1000) return SpotifyKeyAction::SkipDebounce;
    return SpotifyKeyAction::Send;
}

// v0.3.8 (portado da v0.3.5): o que o tick faz com uma espera de "play"
// sem áudio ainda. O retry do tick só faz sentido no COLD-START (o
// Spotify estava iniciando quando o play foi mandado — a tecla ainda
// não tinha para onde ir). No caso "quente" (o Spotify JÁ rodava, a
// tecla foi enviada 1x e não houve áudio — no teste v0.3.7 ela foi
// para o YouTube, que estava aberto junto com o Spotify), NÃO reenvia:
// cada retry alternava o YouTube (log v0.3.4: 4 teclas, retries 1/3,
// 2/3, 3/3, "sem resposta apos 3 tentativas", nenhum áudio; log
// v0.3.7: retries 1/3, 2/3, 3/3, audio=nao em todas as linhas de
// status). Em vez disso, desiste e AVISA o usuário (GiveUpWarn — o
// plugin emite ms3d:notice). O usuário aperta Tocar de novo quando
// quiser (1 tentativa por aperto, com o debounce de 1 s).
//   spotify_running: o processo do Spotify existe.
//   cold_start: a espera começou com o Spotify AINDA NÃO rodando
//     (auto-start por URI — o app estava subindo quando o play veio).
//     false = caso "quente": o Spotify já rodava e a tecla já foi
//     enviada 1x (no teste v0.3.7 ela foi para o YouTube).
//   retries: quantas teclas o tick já reenviou nesta espera.
//   wait_age_ms: ms desde o início da espera (o tick só decide a
//     partir de 5 s; antes disso, KeepWaiting).
enum class PlayRetryAction {
    KeepWaiting,  // < 5 s, ou Spotify ainda não subiu — continua esperando
                  // sem gastar tentativa.
    RetrySend,    // cold-start, retries < 3: reenvia a tecla (o app está
                  // subindo; a tecla ainda não tinha para onde ir).
    GiveUpWarn,   // quente sem áudio, ou cold-start sem resposta após
                  // 3 retries: desiste da espera E AVISA o usuário
                  // (ms3d:notice) — nunca martela a tecla.
};

inline PlayRetryAction decide_play_retry(bool spotify_running,
                                         bool cold_start, int retries,
                                         long long wait_age_ms) {
    if (wait_age_ms < 5000) return PlayRetryAction::KeepWaiting;
    if (!spotify_running) return PlayRetryAction::KeepWaiting;
    if (!cold_start) return PlayRetryAction::GiveUpWarn;
    if (retries < 3) return PlayRetryAction::RetrySend;
    return PlayRetryAction::GiveUpWarn;
}

}  // namespace ms3d
