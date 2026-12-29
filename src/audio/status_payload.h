// MuseSound3DBox — status_payload.h
// v0.3.8 (portado da v0.3.5, junto com o WM_APPCOMMAND): construção
// do payload JSON de ms3d:status e ms3d:notice. Header-only para o
// smoke test validar com um parser JSON de verdade.
//
// O BUG (log v0.3.4, 48x "Host event 'ms3d:status' dropped"): a v0.3.4
// escreveu o payload com UM NÍVEL A MAIS de escape — o arquivo continha
// literalmente "{\\\"text\\\":\\\"..." que em valor C++ vira
// {\"text\":\"...\",\"sounding\":1,\"audio\":0} — JSON INVÁLIDO. O host
// descartou TODOS os ms3d:status, S.box_sounding nunca atualizou no
// .luau e o botão único Tocar/Pausar nunca virou "Pausar" ("a opção
// pausar sumiu"). A v0.3.3 tinha "{\"text\":\"" + json_escape(text) +
// "\"}" — payload {"text":"..."} VÁLIDO — e o log da v0.3.3 tem ZERO
// drops. Este header é a forma certa (a mesma da v0.3.3, mais os campos
// sounding/audio da v0.3.4) num só lugar, testado pelo smoke test com
// python json.loads — o teste FALHA com o payload da v0.3.4 e PASSA com
// este. Nunca montar JSON de evento na mão em plugin.cpp de novo.
//
// NOTA v0.3.8: o build_notice_payload da v0.3.5 VOLTOU — o ms3d:notice
// (aviso "Spotify nao respondeu...") é parte do conserto do YouTube
// (WM_APPCOMMAND + retry quente que desiste e avisa), portado da
// v0.3.5 para a 0.3.8. Na v0.3.7 ele tinha ficado de fora junto com o
// resto do conserto do YouTube.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

namespace ms3d {

// Escapes a string for embedding in a JSON "..." value (track titles
// come from file names, which may contain quotes or backslashes).
// Control characters (< 0x20) are dropped — the titles never need them.
inline std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (static_cast<unsigned char>(c) < 0x20) continue;
        out += c;
    }
    return out;
}

// ms3d:status — {"text":"...","sounding":0|1,"audio":0|1}. sounding/audio
// são NÚMEROS (1/0, sem aspas): o .luau lê data.sounding direto da
// tabela e, se vier como string, do padrão '"sounding"%s*:%s*(%d+)'.
inline std::string build_status_payload(const std::string& text,
                                        bool sounding, bool audio) {
    return std::string("{\"text\":\"") + json_escape(text) +
           "\",\"sounding\":" + (sounding ? "1" : "0") +
           ",\"audio\":" + (audio ? "1" : "0") + "}";
}

// ms3d:notice — aviso de uma linha para o menu (via say()), sem tocar
// no texto da faixa nem no estado Tocar/Pausar. Ex.: "Spotify nao
// respondeu - pause a midia do navegador e aperte Tocar de novo".
inline std::string build_notice_payload(const std::string& text) {
    return std::string("{\"text\":\"") + json_escape(text) + "\"}";
}

}  // namespace ms3d
