// =====================================================================
//  Assistente de Mesa - script para o Google Apps Script
//
//  Ele lê a sua Agenda do Google e devolve só os compromissos de hoje
//  e de amanhã, num formato simples que a placa entende.
//
//  A CHAVE abaixo é uma senha: só quem souber ela recebe a agenda.
//  Ela já está igual à do arquivo segredos.h da placa. Não compartilhe.
// =====================================================================

const CHAVE = 'INVENTE_UMA_CHAVE';   // a mesma do segredos.h
const MAX_EVENTOS = 8;

function doGet(e) {
  if (!e || !e.parameter || e.parameter.chave !== CHAVE) {
    return responder({ erro: 'chave invalida' });
  }

  // De agora até o fim de amanhã
  const agora = new Date();
  const fim = new Date(agora);
  fim.setDate(fim.getDate() + 1);
  fim.setHours(23, 59, 59, 999);

  const eventos = CalendarApp.getDefaultCalendar()
    .getEvents(agora, fim)
    .sort((a, b) => a.getStartTime() - b.getStartTime())
    .slice(0, MAX_EVENTOS)
    .map(ev => ({
      titulo: ev.getTitle().substring(0, 40),
      inicio: Math.floor(ev.getStartTime().getTime() / 1000),  // segundos desde 1970
      fim: Math.floor(ev.getEndTime().getTime() / 1000),
      diaInteiro: ev.isAllDayEvent()
    }));

  return responder({ eventos: eventos });
}

function responder(objeto) {
  return ContentService.createTextOutput(JSON.stringify(objeto))
    .setMimeType(ContentService.MimeType.JSON);
}

// Rode esta função UMA vez pelo editor (botão "Executar"):
// o Google vai pedir sua permissão para o script ler a agenda.
function testar() {
  Logger.log(doGet({ parameter: { chave: CHAVE } }).getContent());
}
