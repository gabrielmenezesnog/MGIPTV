#pragma once

#include <functional>

// A borealis tem uma única thread para `brls::async`. Sem prioridade, uma
// lista de canais só carregava depois de todos os pôsteres já pedidos (até 6s
// cada), e o app parecia preso em "Carregando..." (issue #1 do projeto
// original). Aqui os dados passam na frente das imagens, sem criar threads.
namespace iptv {

// Carregamento que o usuário está esperando (categorias, itens, busca).
void runData(std::function<void()> task);

// Download de pôster. `task(true)` = descartado, só liberar os recursos.
void runImage(std::function<void(bool cancelled)> task);

}  // namespace iptv
