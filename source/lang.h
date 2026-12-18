// The app's texts in the EU HOME Menu's languages, picked by the console's system language.
// Texts that don't fit their box are drawn smaller (see textFit in main.c).
#pragma once

typedef struct {
    const char *msbt;  // the HOME Menu's status bar texts for this language: romfs message_hud/<msbt>
    const char *names[NUM_OPTIONS];
    const char *choices[NUM_OPTIONS][4];
    const char *help[NUM_OPTIONS];
    const char *heading, *option, *setting, *quit, *save;
    const char *notSaved, *saving, *restarting, *restartYourself, *writeFailed, *ampmDate;
    const char *cantRead, *badVersion, *japan, *usSoon, *euOnly;
    const char *regions[7], *unknownRegion;  // CFG_REGION_JPN .. CFG_REGION_TWN
} Lang;

static const Lang english = {
    "EU_English",
    { "Battery %", "Battery icon", "Clock", "Hour zero", "Date", "Steps/coins", "Steps/coins swap" },
    { { "Off", "On" }, { "Normal", "25% per bar" }, { "24-hour", "12-hour", "12-hour am/pm" },
      { "Default", "Always (09)", "Never (9)" }, { "Default", "No weekday", "Weekday only", "Hidden" },
      { "Alternate", "Steps only", "Coins only", "Hidden" }, { "Every 6s", "Every 12s", "Every 24s" } },
    { "The battery level next to the clock.", "Each bar of the battery icon stands for 25%.",
      "am/pm needs a Date setting other than Default, to make room.", "A leading zero on the hour: 09:07 or 9:07.",
      "How much of the date to show.", "Which counter to show: steps, Play Coins or both in turn.",
      "How often steps and Play Coins take turns." },
    "Status bar", "Option", "Setting", "Quit", "Save & restart",
    "Not saved yet.", "Saving...", "Saved. Restarting...", "Saved. Restart the 3DS to apply.",
    "Failed writing to the SD card.", "am/pm needs a shorter Date.",
    "Can't read the HOME Menu files.", "This HOME Menu isn't supported.", "Japan isn't supported yet.",
    "US support is coming soon.", "Only EU consoles are supported.",
    { "JP console", "US console", "EU console", "AU console", "CN console", "KR console", "TW console" },
    "Unknown region",
};

static const Lang french = {
    "EU_French",
    { "Batterie %", "Icône batterie", "Horloge", "Zéro de l'heure", "Date", "Pas/pièces", "Alternance pas/pièces" },
    { { "Non", "Oui" }, { "Normale", "25 % par barre" }, { "24 heures", "12 heures", "12 h am/pm" },
      { "Par défaut", "Toujours (09)", "Jamais (9)" }, { "Par défaut", "Sans jour", "Jour seul", "Masquée" },
      { "Alterner", "Pas seuls", "Pièces seules", "Masqués" }, { "Toutes les 6 s", "Toutes les 12 s", "Toutes les 24 s" } },
    { "Le niveau de batterie à côté de l'heure.", "Chaque barre de l'icône de batterie vaut 25 %.",
      "am/pm demande un réglage Date autre que Par défaut, pour avoir la place.",
      "Un zéro devant l'heure : 09:07 ou 9:07.", "Quelle partie de la date afficher.",
      "Quel compteur afficher : pas, pièces de jeu ou les deux à tour de rôle.",
      "À quelle fréquence les pas et les pièces de jeu alternent." },
    "Barre d'état", "Option", "Réglage", "Quitter", "Sauver et redémarrer",
    "Pas encore enregistré.", "Enregistrement...", "Enregistré. Redémarrage...", "Enregistré. Redémarrez la 3DS.",
    "Échec d'écriture sur la carte SD.", "am/pm demande une Date plus courte.",
    "Impossible de lire le menu HOME.", "Ce menu HOME n'est pas pris en charge.", "Japon pas encore pris en charge.",
    "Prise en charge US bientôt.", "Consoles EU uniquement.",
    { "Console JP", "Console US", "Console EU", "Console AU", "Console CN", "Console KR", "Console TW" },
    "Région inconnue",
};

static const Lang german = {
    "EU_German",
    { "Akku %", "Akku-Symbol", "Uhr", "Führende Null", "Datum", "Schritte/Münzen", "Wechsel Schritte/Münzen" },
    { { "Aus", "An" }, { "Normal", "25 % pro Balken" }, { "24 Stunden", "12 Stunden", "12 Std. am/pm" },
      { "Standard", "Immer (09)", "Nie (9)" }, { "Standard", "Ohne Wochentag", "Nur Wochentag", "Ausgeblendet" },
      { "Abwechselnd", "Nur Schritte", "Nur Münzen", "Ausgeblendet" }, { "Alle 6 s", "Alle 12 s", "Alle 24 s" } },
    { "Der Akkustand neben der Uhrzeit.", "Jeder Balken des Akku-Symbols steht für 25 %.",
      "am/pm braucht eine andere Datum-Einstellung als Standard, damit es passt.",
      "Eine führende Null bei der Stunde: 09:07 oder 9:07.", "Wie viel vom Datum angezeigt wird.",
      "Welcher Zähler angezeigt wird: Schritte, Spielmünzen oder beide im Wechsel.",
      "Wie oft Schritte und Spielmünzen wechseln." },
    "Statusleiste", "Option", "Einstellung", "Beenden", "Speichern & Neustart",
    "Noch nicht gespeichert.", "Speichern...", "Gespeichert. Neustart...", "Gespeichert. 3DS neu starten.",
    "Fehler beim Schreiben auf die SD-Karte.", "am/pm braucht ein kürzeres Datum.",
    "HOME-Menü kann nicht gelesen werden.", "Dieses HOME-Menü wird nicht unterstützt.",
    "Japan wird noch nicht unterstützt.", "US-Unterstützung kommt bald.", "Nur EU-Konsolen werden unterstützt.",
    { "JP-Konsole", "US-Konsole", "EU-Konsole", "AU-Konsole", "CN-Konsole", "KR-Konsole", "TW-Konsole" },
    "Unbekannte Region",
};

static const Lang italian = {
    "EU_Italian",
    { "Batteria %", "Icona batteria", "Orologio", "Zero dell'ora", "Data", "Passi/monete", "Alternanza passi/monete" },
    { { "No", "Sì" }, { "Normale", "25% per tacca" }, { "24 ore", "12 ore", "12 ore am/pm" },
      { "Predefinito", "Sempre (09)", "Mai (9)" }, { "Predefinita", "Senza giorno", "Solo giorno", "Nascosta" },
      { "Alternati", "Solo passi", "Solo monete", "Nascosti" }, { "Ogni 6 s", "Ogni 12 s", "Ogni 24 s" } },
    { "Il livello della batteria accanto all'ora.", "Ogni tacca dell'icona della batteria vale il 25%.",
      "am/pm richiede un'impostazione Data diversa da Predefinita, per fare spazio.",
      "Uno zero davanti all'ora: 09:07 o 9:07.", "Quanta parte della data mostrare.",
      "Quale contatore mostrare: passi, monete di gioco o entrambi a turno.",
      "Ogni quanto si alternano passi e monete di gioco." },
    "Barra di stato", "Opzione", "Impostazione", "Esci", "Salva e riavvia",
    "Non ancora salvato.", "Salvataggio...", "Salvato. Riavvio...", "Salvato. Riavvia il 3DS.",
    "Errore di scrittura sulla scheda SD.", "am/pm richiede una Data più corta.",
    "Impossibile leggere il menu HOME.", "Questo menu HOME non è supportato.", "Giappone non ancora supportato.",
    "Supporto USA in arrivo.", "Solo console EU supportate.",
    { "Console JP", "Console US", "Console EU", "Console AU", "Console CN", "Console KR", "Console TW" },
    "Regione sconosciuta",
};

static const Lang spanish = {
    "EU_Spanish",
    { "Batería %", "Icono de batería", "Reloj", "Cero en la hora", "Fecha", "Pasos/monedas", "Cambio pasos/monedas" },
    { { "No", "Sí" }, { "Normal", "25% por barra" }, { "24 horas", "12 horas", "12 h am/pm" },
      { "Predeterminado", "Siempre (09)", "Nunca (9)" }, { "Predeterminada", "Sin día", "Solo día", "Oculta" },
      { "Alternar", "Solo pasos", "Solo monedas", "Oculto" }, { "Cada 6 s", "Cada 12 s", "Cada 24 s" } },
    { "El nivel de batería junto al reloj.", "Cada barra del icono de batería vale un 25%.",
      "am/pm necesita un ajuste de Fecha distinto de Predeterminada, para que quepa.",
      "Un cero delante de la hora: 09:07 o 9:07.", "Cuánto de la fecha se muestra.",
      "Qué contador mostrar: pasos, monedas de juego o ambos por turnos.",
      "Cada cuánto se alternan los pasos y las monedas de juego." },
    "Barra de estado", "Opción", "Ajuste", "Salir", "Guardar y reiniciar",
    "Sin guardar.", "Guardando...", "Guardado. Reiniciando...", "Guardado. Reinicia la 3DS.",
    "Error al escribir en la tarjeta SD.", "am/pm necesita una Fecha más corta.",
    "No se puede leer el menú HOME.", "Este menú HOME no es compatible.", "Japón aún no es compatible.",
    "Pronto será compatible con EE. UU.", "Solo consolas europeas.",
    { "Consola JP", "Consola US", "Consola EU", "Consola AU", "Consola CN", "Consola KR", "Consola TW" },
    "Región desconocida",
};

static const Lang dutch = {
    "EU_Dutch",
    { "Batterij %", "Batterij-icoon", "Klok", "Voorloopnul", "Datum", "Stappen/munten", "Wissel stappen/munten" },
    { { "Uit", "Aan" }, { "Normaal", "25% per balkje" }, { "24 uur", "12 uur", "12 uur am/pm" },
      { "Standaard", "Altijd (09)", "Nooit (9)" }, { "Standaard", "Zonder dag", "Alleen dag", "Verborgen" },
      { "Afwisselend", "Alleen stappen", "Alleen munten", "Verborgen" }, { "Elke 6 s", "Elke 12 s", "Elke 24 s" } },
    { "Het batterijniveau naast de klok.", "Elk balkje van het batterij-icoon staat voor 25%.",
      "am/pm heeft een andere Datum-instelling dan Standaard nodig, voor de ruimte.",
      "Een voorloopnul bij het uur: 09:07 of 9:07.", "Hoeveel van de datum getoond wordt.",
      "Welke teller getoond wordt: stappen, speelmunten of beide om de beurt.",
      "Hoe vaak stappen en speelmunten wisselen." },
    "Statusbalk", "Optie", "Instelling", "Stoppen", "Opslaan & herstarten",
    "Nog niet opgeslagen.", "Opslaan...", "Opgeslagen. Herstarten...", "Opgeslagen. Herstart de 3DS.",
    "Schrijven naar de SD-kaart mislukt.", "am/pm heeft een kortere Datum nodig.",
    "Kan het HOME-menu niet lezen.", "Dit HOME-menu wordt niet ondersteund.", "Japan wordt nog niet ondersteund.",
    "Ondersteuning voor de VS komt eraan.", "Alleen EU-consoles.",
    { "JP-console", "US-console", "EU-console", "AU-console", "CN-console", "KR-console", "TW-console" },
    "Onbekende regio",
};

static const Lang portuguese = {
    "EU_Portuguese",
    { "Bateria %", "Ícone da bateria", "Relógio", "Zero na hora", "Data", "Passos/moedas", "Troca passos/moedas" },
    { { "Não", "Sim" }, { "Normal", "25% por barra" }, { "24 horas", "12 horas", "12 h am/pm" },
      { "Predefinido", "Sempre (09)", "Nunca (9)" }, { "Predefinida", "Sem dia", "Só o dia", "Oculta" },
      { "Alternar", "Só passos", "Só moedas", "Oculto" }, { "A cada 6 s", "A cada 12 s", "A cada 24 s" } },
    { "O nível da bateria ao lado do relógio.", "Cada barra do ícone da bateria vale 25%.",
      "am/pm precisa de uma definição de Data diferente de Predefinida, para caber.",
      "Um zero antes da hora: 09:07 ou 9:07.", "Quanto da data mostrar.",
      "Que contador mostrar: passos, moedas de jogo ou ambos à vez.",
      "Com que frequência os passos e as moedas de jogo alternam." },
    "Barra de estado", "Opção", "Definição", "Sair", "Guardar e reiniciar",
    "Ainda não guardado.", "A guardar...", "Guardado. A reiniciar...", "Guardado. Reinicia a 3DS.",
    "Erro ao escrever no cartão SD.", "am/pm precisa de uma Data mais curta.",
    "Não é possível ler o menu HOME.", "Este menu HOME não é suportado.", "Japão ainda não é suportado.",
    "Suporte para os EUA em breve.", "Só consolas europeias.",
    { "Consola JP", "Consola US", "Consola EU", "Consola AU", "Consola CN", "Consola KR", "Consola TW" },
    "Região desconhecida",
};

static const Lang russian = {
    "EU_Russian",
    { "Заряд %", "Значок батареи", "Часы", "Ноль в часах", "Дата", "Шаги/монеты", "Смена шагов/монет" },
    { { "Выкл.", "Вкл." }, { "Обычный", "25% на деление" }, { "24 часа", "12 часов", "12 ч am/pm" },
      { "По умолчанию", "Всегда (09)", "Никогда (9)" }, { "По умолчанию", "Без дня недели", "Только день недели", "Скрыта" },
      { "По очереди", "Только шаги", "Только монеты", "Скрыто" }, { "Каждые 6 с", "Каждые 12 с", "Каждые 24 с" } },
    { "Уровень заряда рядом с часами.", "Каждое деление значка батареи равно 25%.",
      "Для am/pm нужна настройка Дата, отличная от По умолчанию, чтобы хватило места.",
      "Ноль перед часом: 09:07 или 9:07.", "Какую часть даты показывать.",
      "Какой счётчик показывать: шаги, игровые монеты или оба по очереди.",
      "Как часто сменяются шаги и игровые монеты." },
    "Строка состояния", "Параметр", "Значение", "Выход", "Сохранить и перезапустить",
    "Не сохранено.", "Сохранение...", "Сохранено. Перезапуск...", "Сохранено. Перезапустите 3DS.",
    "Ошибка записи на SD-карту.", "Для am/pm нужна более короткая дата.",
    "Не удаётся прочитать меню HOME.", "Это меню HOME не поддерживается.", "Япония пока не поддерживается.",
    "Поддержка США скоро появится.", "Только для европейских консолей.",
    { "Консоль JP", "Консоль US", "Консоль EU", "Консоль AU", "Консоль CN", "Консоль KR", "Консоль TW" },
    "Регион неизвестен",
};

// By CFG_LANGUAGE_*: the EU HOME Menu's languages; others get English.
static const Lang *languageFor(int systemLanguage)
{
    switch (systemLanguage) {
    case 2: return &french;      // CFG_LANGUAGE_FR
    case 3: return &german;      // CFG_LANGUAGE_DE
    case 4: return &italian;     // CFG_LANGUAGE_IT
    case 5: return &spanish;     // CFG_LANGUAGE_ES
    case 8: return &dutch;       // CFG_LANGUAGE_NL
    case 9: return &portuguese;  // CFG_LANGUAGE_PT
    case 10: return &russian;    // CFG_LANGUAGE_RU
    default: return &english;
    }
}
