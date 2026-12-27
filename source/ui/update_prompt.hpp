#pragma once

namespace iptv {

// Consulta o GitHub e, se houver versão nova, oferece baixar e instalar.
// `manual`: true quando o usuário pediu (mostra também "já está atualizado" e
// erros); false na checagem de abertura, que só aparece se houver novidade.
void checkForUpdates(bool manual);

}  // namespace iptv
