// Options menu (Switch): opened and closed with ZR, the game pauses while it is open.
// Sections: Graphics, Cheats, Saved data, Language, About. Texts in English, Spanish, French and Italian.
// Settings are kept in config.txt (render_scale_handheld, render_scale_docked, show_fps, cheats, save_100,
// language, menu_language).
#ifdef __SWITCH__
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <switch.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../../third_party/imgui/imgui.h"
#include "../../third_party/stb/stb_image.h"
#include "../hle/cheats.h"
#include "ufc_menu.h"

#define CONFIG_PATH "sdmc:/switch/undisputednx/config.txt"

// ------------------------------------------------------------------ texts

enum Lang { L_EN, L_ES, L_FR, L_IT, L_N };
static int s_lang = L_ES;

enum Str {
    S_TITLE, S_PAUSED,
    S_TAB_GFX, S_TAB_CHEATS, S_TAB_SAVES, S_TAB_LANG, S_TAB_ABOUT,
    S_HINT_SELECT, S_HINT_BACK, S_HINT_SECTION, S_HINT_CLOSE, S_HINT_CHANGE,
    S_RES_HANDHELD, S_RES_DOCK, S_RES_HELP, S_RES_PSP,
    S_PERF, S_PERF_OFF, S_PERF_FPS, S_PERF_FULL, S_PERF_HELP,
    S_DEFAULTS, S_DEFAULTS_DONE,
    S_ON, S_OFF,
    S_CHEATS_INTRO, S_CHEATS_ACTIVE, S_CHEAT_CONFLICT, S_APPLY, S_ACTIVE, S_CHEAT_APPLIED, S_CHEAT_NOT_HERE,
    S_SAVE100, S_SAVE100_HELP, S_SAVE100_MISSING, S_SAVE100_FOUND,
    S_SAVES_INTRO, S_SAVES_EMPTY, S_SAVES_DELETE_Q, S_SAVES_DELETE_WARN, S_DELETE, S_CANCEL, S_SAVES_DELETED,
    S_SAVES_FAILED, S_SAVES_USING_100, S_SAVES_PRESS_A,
    S_MENU_LANG, S_GAME_LANG, S_RESTART_NOTE, S_RESTART_PENDING,
    S_ABOUT_TEXT, S_ABOUT_ZR, S_BUILD,
    S_COUNT
};

// one row per string: English, Spanish, French, Italian
static const char *const k_str[S_COUNT][L_N] = {
    {"Options", "Opciones", "Options", "Opzioni"},
    {"Game paused", "Juego en pausa", "Jeu en pause", "Gioco in pausa"},
    {"Graphics", "Gráficos", "Graphismes", "Grafica"},
    {"Cheats", "Trucos", "Codes", "Trucchi"},
    {"Saved data", "Datos guardados", "Sauvegardes", "Dati salvati"},
    {"Language", "Idioma", "Langue", "Lingua"},
    {"About", "Acerca de", "À propos", "Info"},
    {"Select", "Elegir", "Choisir", "Scegli"},
    {"Back", "Atrás", "Retour", "Indietro"},
    {"Section", "Sección", "Section", "Sezione"},
    {"Close", "Cerrar", "Fermer", "Chiudi"},
    {"Change", "Cambiar", "Changer", "Cambia"},
    {"Resolution in handheld mode", "Resolución en modo portátil", "Résolution en mode portable",
     "Risoluzione in modalità portatile"},
    {"Resolution on the TV (dock)", "Resolución en la TV (dock)", "Résolution sur la TV (station)",
     "Risoluzione sulla TV (dock)"},
    {"Higher is sharper but needs more from the console. Recommended: 2x handheld, 3x on the TV.",
     "Más alta se ve más nítida, pero exige más a la consola. Recomendado: 2x en portátil y 3x en la TV.",
     "Plus elle est haute, plus l'image est nette, mais la console travaille plus. Conseillé : 2x en portable, 3x sur la TV.",
     "Più è alta, più l'immagine è nitida, ma la console lavora di più. Consigliato: 2x in portatile, 3x sulla TV."},
    {"original PSP", "PSP original", "PSP d'origine", "PSP originale"},
    {"Performance counter", "Contador de rendimiento", "Compteur de performances", "Contatore prestazioni"},
    {"Off", "Apagado", "Désactivé", "Spento"},
    {"FPS", "FPS", "FPS", "FPS"},
    {"FPS + CPU + GPU", "FPS + CPU + GPU", "FPS + CPU + GPU", "FPS + CPU + GPU"},
    {"Shows the frames per second in the top-left corner. The game runs at 30.",
     "Muestra los fotogramas por segundo en la esquina superior izquierda. El juego va a 30.",
     "Affiche les images par seconde en haut à gauche. Le jeu tourne à 30.",
     "Mostra i fotogrammi al secondo in alto a sinistra. Il gioco va a 30."},
    {"Restore defaults", "Restablecer valores", "Valeurs par défaut", "Ripristina predefiniti"},
    {"Default graphics restored.", "Gráficos restablecidos.", "Graphismes rétablis.", "Grafica ripristinata."},
    {"ON", "SÍ", "OUI", "SÌ"},
    {"OFF", "NO", "NON", "NO"},
    {"Open this menu on your fighter's screen in Career or in Create a Fighter, then apply a cheat. It changes the values once: save your game to keep them.",
     "Abre este menú en la pantalla de tu luchador en Carrera o en Crear luchador y aplica un truco. Cambia los valores una vez: guarda la partida para conservarlos.",
     "Ouvrez ce menu sur l'écran de votre combattant en Carrière ou en Création de combattant, puis appliquez un code. Il modifie les valeurs une fois : sauvegardez pour les garder.",
     "Apri questo menu nella schermata del tuo lottatore in Carriera o in Crea lottatore, poi applica un trucco. Cambia i valori una volta: salva la partita per mantenerli."},
    {"active", "activos", "actifs", "attivi"},
    {"Turned off \"%s\": both change the same value.", "Se apagó \"%s\": los dos cambian el mismo valor.",
     "\"%s\" désactivé : les deux modifient la même valeur.", "\"%s\" spento: entrambi cambiano lo stesso valore."},
    {"APPLY", "APLICAR", "APPLIQUER", "APPLICA"},
    {"ACTIVE", "ACTIVO", "ACTIF", "ATTIVO"},
    {"Applied: %s. Save your game to keep it.", "Aplicado: %s. Guarda la partida para conservarlo.",
     "Appliqué : %s. Sauvegardez pour le garder.", "Applicato: %s. Salva la partita per mantenerlo."},
    {"\"%s\" can't be applied on this screen. Go to your fighter's screen in Career or Create a Fighter and try again.",
     "\"%s\" no se puede aplicar en esta pantalla. Ve a la pantalla de tu luchador en Carrera o en Crear luchador y vuelve a intentarlo.",
     "\"%s\" ne peut pas être appliqué sur cet écran. Allez sur l'écran de votre combattant en Carrière ou en Création et réessayez.",
     "\"%s\" non si può applicare in questa schermata. Vai alla schermata del tuo lottatore in Carriera o in Crea lottatore e riprova."},
    {"100% save *", "Partida al 100% *", "Sauvegarde à 100 % *", "Salvataggio al 100% *"},
    {"Plays with a save that has everything unlocked. Your own saves are kept apart and come back when you turn it off.",
     "Juega con una partida con todo desbloqueado. Tus partidas se guardan aparte y vuelven al apagarlo.",
     "Joue avec une sauvegarde où tout est débloqué. Vos propres sauvegardes restent à part et reviennent quand vous le désactivez.",
     "Gioca con un salvataggio con tutto sbloccato. I tuoi salvataggi restano a parte e tornano quando lo spegni."},
    {"No 100% save found. Copy it to switch/undisputednx/ms0/PSP/SAVEDATA_100/ on the microSD.",
     "No hay partida al 100%. Cópiala en switch/undisputednx/ms0/PSP/SAVEDATA_100/ de la microSD.",
     "Aucune sauvegarde à 100 %. Copiez-la dans switch/undisputednx/ms0/PSP/SAVEDATA_100/ sur la microSD.",
     "Nessun salvataggio al 100%. Copialo in switch/undisputednx/ms0/PSP/SAVEDATA_100/ sulla microSD."},
    {"100% save ready.", "Partida al 100% lista.", "Sauvegarde à 100 % prête.", "Salvataggio al 100% pronto."},
    {"Your saved data, as on the PSP. Choose one and press \xEE\x82\xA0 to delete it.",
     "Tus datos guardados, como en la PSP. Elige uno y pulsa \xEE\x82\xA0 para eliminarlo.",
     "Vos sauvegardes, comme sur la PSP. Choisissez-en une et appuyez sur \xEE\x82\xA0 pour la supprimer.",
     "I tuoi dati salvati, come sulla PSP. Scegline uno e premi \xEE\x82\xA0 per eliminarlo."},
    {"No saved data yet.", "Todavía no hay datos guardados.", "Aucune sauvegarde pour l'instant.",
     "Ancora nessun dato salvato."},
    {"Delete this saved data?", "¿Eliminar estos datos guardados?", "Supprimer cette sauvegarde ?",
     "Eliminare questi dati salvati?"},
    {"It can't be recovered afterwards.", "No se podrán recuperar después.", "Elle ne pourra pas être récupérée.",
     "Non potranno essere recuperati."},
    {"Delete", "Eliminar", "Supprimer", "Elimina"},
    {"Cancel", "Cancelar", "Annuler", "Annulla"},
    {"Saved data deleted.", "Datos guardados eliminados.", "Sauvegarde supprimée.", "Dati salvati eliminati."},
    {"Could not delete it.", "No se pudo eliminar.", "Impossible de la supprimer.", "Impossibile eliminarli."},
    {"Showing the 100% save folder (the option is on).", "Se muestra la carpeta de la partida al 100% (la opción está activada).",
     "Dossier de la sauvegarde à 100 % affiché (l'option est activée).",
     "Cartella del salvataggio al 100% mostrata (l'opzione è attiva)."},
    {"Delete", "Eliminar", "Supprimer", "Elimina"},
    {"Menu language", "Idioma del menú", "Langue du menu", "Lingua del menu"},
    {"Game language *", "Idioma del juego *", "Langue du jeu *", "Lingua del gioco *"},
    {"* Changes are applied when you restart the game.", "* Los cambios se aplican al reiniciar el juego.",
     "* Les changements s'appliquent au redémarrage du jeu.", "* Le modifiche si applicano al riavvio del gioco."},
    {"Restart the game to apply the changes marked with *.", "Reinicia el juego para aplicar los cambios marcados con *.",
     "Redémarrez le jeu pour appliquer les changements marqués *.", "Riavvia il gioco per applicare le modifiche con *."},
    {"Native port of UFC Undisputed 2010 (PSP) for Nintendo Switch. It runs from your own copy of the game.",
     "Port nativo de UFC Undisputed 2010 (PSP) para Nintendo Switch. Funciona con tu propia copia del juego.",
     "Portage natif de UFC Undisputed 2010 (PSP) pour Nintendo Switch. Il fonctionne avec votre propre copie du jeu.",
     "Port nativo di UFC Undisputed 2010 (PSP) per Nintendo Switch. Funziona con la tua copia del gioco."},
    {"Press \xEE\x82\xA7 at any moment to open or close this menu. The game waits while it is open.",
     "Pulsa \xEE\x82\xA7 en cualquier momento para abrir o cerrar este menú. El juego espera mientras está abierto.",
     "Appuyez sur \xEE\x82\xA7 à tout moment pour ouvrir ou fermer ce menu. Le jeu attend pendant qu'il est ouvert.",
     "Premi \xEE\x82\xA7 in qualsiasi momento per aprire o chiudere questo menu. Il gioco attende mentre è aperto."},
    {"Version", "Versión", "Version", "Versione"},
};
static const char *T(Str s) { return k_str[s][s_lang]; }

// cheats: name and description, in the order of cheats.c
static const char *const k_cheat_text[][L_N][2] = {
    {{"Full conditioning, no fatigue", "Career: your fighter is always at 100% conditioning and 0% fatigue."},
     {"Condición al 100%, sin fatiga", "Carrera: tu luchador siempre está al 100% de condición física y 0% de fatiga."},
     {"Condition à 100 %, sans fatigue", "Carrière : votre combattant est toujours à 100 % de condition et 0 % de fatigue."},
     {"Condizione al 100%, niente fatica", "Carriera: il tuo lottatore è sempre al 100% di condizione e 0% di fatica."}},
    {{"999 Create a Fighter points", "Create a Fighter: 999 points to build your new fighter."},
     {"999 puntos de Crear luchador", "Crear luchador: 999 puntos para armar a tu nuevo luchador."},
     {"999 points de Création de combattant", "Création de combattant : 999 points pour votre nouveau combattant."},
     {"999 punti Crea lottatore", "Crea lottatore: 999 punti per il tuo nuovo lottatore."}},
    {{"999 career points", "Career: 999 points to improve your fighter."},
     {"999 puntos de carrera", "Carrera: 999 puntos para mejorar a tu luchador."},
     {"999 points de carrière", "Carrière : 999 points pour améliorer votre combattant."},
     {"999 punti carriera", "Carriera: 999 punti per migliorare il tuo lottatore."}},
    {{"Raise reputation", "Career: raises your fighter's reputation."},
     {"Subir la reputación", "Carrera: sube la reputación de tu luchador."},
     {"Augmenter la réputation", "Carrière : augmente la réputation de votre combattant."},
     {"Aumenta la reputazione", "Carriera: aumenta la reputazione del tuo lottatore."}},
    {{"Max skill points", "Career: 99 skill points to spend after each training camp."},
     {"Puntos de habilidad al máximo", "Carrera: 99 puntos de habilidad para repartir tras cada campamento."},
     {"Points de compétence au maximum", "Carrière : 99 points de compétence à répartir après chaque camp."},
     {"Punti abilità al massimo", "Carriera: 99 punti abilità da distribuire dopo ogni ritiro."}},
    {{"Attributes at 99", "Career: strength, speed and cardio at 99."},
     {"Atributos al 99", "Carrera: fuerza, velocidad y resistencia al 99."},
     {"Attributs à 99", "Carrière : force, vitesse et endurance à 99."},
     {"Attributi a 99", "Carriera: forza, velocità e resistenza a 99."}},
    {{"All skills at 99", "Career: every striking, grappling and submission skill at 99."},
     {"Todas las habilidades al 99", "Carrera: todas las habilidades de golpeo, lucha y sumisión al 99."},
     {"Toutes les compétences à 99", "Carrière : toutes les compétences de frappe, de lutte et de soumission à 99."},
     {"Tutte le abilità a 99", "Carriera: tutte le abilità di colpi, lotta e sottomissione a 99."}},
    {{"Max credits", "99,999 credits."},
     {"Créditos al máximo", "99.999 créditos."},
     {"Crédits au maximum", "99 999 crédits."},
     {"Crediti al massimo", "99.999 crediti."}},
    {{"Max money", "Career: 99,999 dollars."},
     {"Dinero al máximo", "Carrera: 99.999 dólares."},
     {"Argent au maximum", "Carrière : 99 999 dollars."},
     {"Soldi al massimo", "Carriera: 99.999 dollari."}},
};

// ------------------------------------------------------------------ config.txt

static std::string cfg_get(const char *key, const char *def) {
    const char *v = getenv(key);
    return v ? v : def;
}

// Replace "key=..." in config.txt (or add it at the end), keeping every other line and comment.
static void cfg_set(const char *key, const std::string &value) {
    setenv(key, value.c_str(), 1);
    std::vector<std::string> lines;
    FILE *f = fopen(CONFIG_PATH, "r");
    if (f) {
        char buf[512];
        while (fgets(buf, sizeof buf, f)) {
            size_t n = strlen(buf);
            while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
            lines.push_back(buf);
        }
        fclose(f);
    }
    bool found = false;
    size_t klen = strlen(key);
    for (auto &l : lines) {
        size_t i = 0;
        while (i < l.size() && (l[i] == ' ' || l[i] == '\t')) i++;
        if (l.compare(i, klen, key) != 0) continue;
        size_t j = i + klen;
        while (j < l.size() && (l[j] == ' ' || l[j] == '\t')) j++;
        if (j < l.size() && l[j] == '=') {
            l = std::string(key) + "=" + value;
            found = true;
            break;
        }
    }
    if (!found) lines.push_back(std::string(key) + "=" + value);
    f = fopen(CONFIG_PATH, "w");
    if (!f) {
        fprintf(stderr, "[MENU] could not write %s\n", CONFIG_PATH);
        return;
    }
    for (auto &l : lines) fprintf(f, "%s\n", l.c_str());
    fclose(f);
    fprintf(stderr, "[MENU] config: %s=%s\n", key, value.c_str());
}

// ------------------------------------------------------------------ state

extern "C" {
void tkdr_switch_set_mode_scales(int handheld, int docked);
void tkdr_switch_get_mode_scales(int *handheld, int *docked);
extern float g_nx_stat_cpu_pct, g_nx_stat_gpu_pct;
const char *savedata_root(void);
int save100_install(void);
}

static int s_fps_mode;  // 0 off, 1 fps, 2 fps + cpu + gpu
static int s_section;
static bool s_restart_pending;
static std::string s_notice;  // one line at the bottom of a section (the last thing done)
static double s_notice_until;
static int s_game_lang_boot, s_save100_boot;

static const char *k_menu_lang_codes[L_N] = {"en", "es", "fr", "it"};
static const char *k_menu_lang_names[L_N] = {"English", "Español", "Français", "Italiano"};
static const char *k_game_lang_codes[] = {"en", "es", "fr", "de", "it"};
static const char *k_game_lang_names[] = {"English", "Español", "Français", "Deutsch", "Italiano"};
#define N_GAME_LANG 5

static int game_lang_index(void) {
    std::string l = cfg_get("language", "es");
    for (int i = 0; i < N_GAME_LANG; i++)
        if (!strncasecmp(l.c_str(), k_game_lang_codes[i], 2)) return i;
    return 1;
}

static double now_s(void) { return (double)armGetSystemTick() / (double)armGetSystemTickFreq(); }
static void notice(const std::string &s) {
    s_notice = s;
    s_notice_until = now_s() + 7.0;
}

int ufc_menu_fps_mode(void) { return s_fps_mode; }

void ufc_menu_overlay_text(char *out, size_t n, int fps) {
    if (s_fps_mode == 2 && g_nx_stat_cpu_pct >= 0.f)
        snprintf(out, n, "%d fps   CPU %.0f%%   GPU %.0f%%", fps, g_nx_stat_cpu_pct,
                 g_nx_stat_gpu_pct >= 0.f ? g_nx_stat_gpu_pct : 0.f);
    else snprintf(out, n, "%d fps", fps);
}

// ------------------------------------------------------------------ fonts and style

static ImFont *s_font_big;

static void load_fonts(void) {
    ImGuiIO &io = ImGui::GetIO();
    PlFontData std_font, ext_font;
    Result rc = plInitialize(PlServiceType_User);
    bool ok = R_SUCCEEDED(rc) && R_SUCCEEDED(plGetSharedFontByType(&std_font, PlSharedFontType_Standard));
    bool ext_ok = ok && R_SUCCEEDED(plGetSharedFontByType(&ext_font, PlSharedFontType_NintendoExt));
    fprintf(stderr, "[MENU] system font: %s, button icons: %s\n", ok ? "yes" : "no", ext_ok ? "yes" : "no");
    if (!ok) return;  // ImGui's own font (no accents) as a fallback
    static const ImWchar latin[] = {0x0020, 0x017F, 0x2018, 0x201E, 0x2026, 0x2026, 0};
    static const ImWchar icons[] = {0xE0A0, 0xE0A7, 0};
    for (int k = 0; k < 2; k++) {
        float px = k ? 34.f : 24.f;
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false;
        ImFont *f = io.Fonts->AddFontFromMemoryTTF(std_font.address, (int)std_font.size, px, &cfg, latin);
        if (ext_ok) {
            ImFontConfig m;
            m.FontDataOwnedByAtlas = false;
            m.MergeMode = true;
            io.Fonts->AddFontFromMemoryTTF(ext_font.address, (int)ext_font.size, px, &m, icons);
        }
        if (k) s_font_big = f;
    }
}

static void apply_style(void) {
    ImGuiStyle &st = ImGui::GetStyle();
    st = ImGuiStyle();
    ImGui::StyleColorsDark(&st);
    st.WindowRounding = 14.f;
    st.ChildRounding = 10.f;
    st.FrameRounding = 10.f;
    st.PopupRounding = 12.f;
    st.GrabRounding = 8.f;
    st.WindowPadding = ImVec2(28, 22);
    st.FramePadding = ImVec2(16, 10);
    st.ItemSpacing = ImVec2(14, 12);
    st.WindowBorderSize = 0.f;
    st.ScrollbarSize = 14.f;
    ImVec4 *c = st.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.07f, 0.08f, 0.10f, 0.97f);
    c[ImGuiCol_ChildBg] = ImVec4(0.f, 0.f, 0.f, 0.f);
    c[ImGuiCol_PopupBg] = ImVec4(0.10f, 0.11f, 0.14f, 1.f);
    c[ImGuiCol_Header] = ImVec4(0.16f, 0.17f, 0.21f, 1.f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.75f, 0.10f, 0.12f, 0.85f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.85f, 0.12f, 0.14f, 1.f);
    c[ImGuiCol_Button] = ImVec4(0.18f, 0.19f, 0.23f, 1.f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.75f, 0.10f, 0.12f, 1.f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.85f, 0.12f, 0.14f, 1.f);
    c[ImGuiCol_NavHighlight] = ImVec4(1.f, 1.f, 1.f, 0.9f);
    c[ImGuiCol_Text] = ImVec4(0.95f, 0.95f, 0.96f, 1.f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.62f, 0.64f, 0.70f, 1.f);
    c[ImGuiCol_Separator] = ImVec4(0.25f, 0.26f, 0.30f, 1.f);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.f, 0.f, 0.f, 0.6f);
}

void ufc_menu_init(void) {
    std::string ml = cfg_get("menu_language", "");
    s_lang = -1;
    for (int i = 0; i < L_N; i++)
        if (!strncasecmp(ml.c_str(), k_menu_lang_codes[i], 2)) s_lang = i;
    if (s_lang < 0) {  // follows the game's language until one is chosen
        int g = game_lang_index();
        s_lang = g == 1 ? L_ES : g == 2 ? L_FR : g == 4 ? L_IT : L_EN;
    }
    std::string fps = cfg_get("show_fps", cfg_get("SHOW_FPS", "0").c_str());
    s_fps_mode = atoi(fps.c_str());
    if (s_fps_mode < 0 || s_fps_mode > 2) s_fps_mode = 1;
    s_game_lang_boot = game_lang_index();
    s_save100_boot = cfg_get("save_100", "0") == "1";
    load_fonts();
    apply_style();
}

// ------------------------------------------------------------------ widgets

// A full-width row: label on the left, value on the right. Left / right (or A) change it.
// Returns -1 / +1 when changed, 0 otherwise.
static int option_row(const char *id, const char *label, const char *value, bool wrap_a = true) {
    ImGui::PushID(id);
    float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight() + 6.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::Selectable("##row", false, 0, ImVec2(w, h));
    bool focused = ImGui::IsItemFocused();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    float ty = p.y + (h - ImGui::GetFontSize()) * 0.5f;
    dl->AddText(ImVec2(p.x + 14.f, ty), ImGui::GetColorU32(ImGuiCol_Text), label);
    char v[160];
    // angle quotes around the value of the focused row: left / right change it
    snprintf(v, sizeof v, focused ? "\xC2\xAB  %s  \xC2\xBB" : "%s", value);
    ImVec2 vs = ImGui::CalcTextSize(v);
    dl->AddText(ImVec2(p.x + w - vs.x - 18.f, ty), IM_COL32(255, 210, 90, 255), v);
    int r = 0;
    if (focused) {
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) r = -1;
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) || ImGui::IsKeyPressed(ImGuiKey_RightArrow)) r = 1;
    }
    if (pressed && wrap_a) r = 1;
    ImGui::PopID();
    return r;
}

// A full-width on / off row with a description under it. Returns true when toggled.
static bool toggle_row(const char *id, const char *label, const char *desc, bool on) {
    ImGui::PushID(id);
    float w = ImGui::GetContentRegionAvail().x;
    float wrap = w - 170.f;
    ImVec2 ds = ImGui::CalcTextSize(desc, nullptr, false, wrap);
    float h = ImGui::GetFontSize() + ds.y + 26.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::Selectable("##row", false, 0, ImVec2(w, h));
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddText(ImVec2(p.x + 14.f, p.y + 8.f), ImGui::GetColorU32(ImGuiCol_Text), label);
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + 14.f, p.y + 12.f + ImGui::GetFontSize()),
                ImGui::GetColorU32(ImGuiCol_TextDisabled), desc, nullptr, wrap);
    // switch on the right
    float sw = 92.f, sh = 40.f, sx = p.x + w - sw - 18.f, sy = p.y + (h - sh) * 0.5f;
    dl->AddRectFilled(ImVec2(sx, sy), ImVec2(sx + sw, sy + sh), on ? IM_COL32(40, 160, 75, 255) : IM_COL32(70, 72, 80, 255),
                      sh * 0.5f);
    float kx = on ? sx + sw - sh * 0.5f : sx + sh * 0.5f;
    dl->AddCircleFilled(ImVec2(kx, sy + sh * 0.5f), sh * 0.5f - 4.f, IM_COL32(245, 245, 245, 255));
    const char *t = on ? T(S_ON) : T(S_OFF);
    ImVec2 ts = ImGui::CalcTextSize(t);
    float tx = on ? sx + 12.f : sx + sw - ts.x - 12.f;
    dl->AddText(ImVec2(tx, sy + (sh - ts.y) * 0.5f), IM_COL32(255, 255, 255, 230), t);
    ImGui::PopID();
    return pressed;
}

// A full-width row with a description and an action pill on the right. Returns true when pressed.
static bool action_row(const char *id, const char *label, const char *desc, const char *action, bool done = false) {
    ImGui::PushID(id);
    float w = ImGui::GetContentRegionAvail().x;
    ImVec2 as = ImGui::CalcTextSize(action);
    float pw = as.x + 36.f, wrap = w - pw - 60.f;
    ImVec2 ds = ImGui::CalcTextSize(desc, nullptr, false, wrap);
    float h = ImGui::GetFontSize() + ds.y + 26.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::Selectable("##row", false, 0, ImVec2(w, h));
    bool focused = ImGui::IsItemFocused();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddText(ImVec2(p.x + 14.f, p.y + 8.f), ImGui::GetColorU32(ImGuiCol_Text), label);
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + 14.f, p.y + 12.f + ImGui::GetFontSize()),
                ImGui::GetColorU32(ImGuiCol_TextDisabled), desc, nullptr, wrap);
    float ph = as.y + 16.f, px = p.x + w - pw - 18.f, py = p.y + (h - ph) * 0.5f;
    dl->AddRectFilled(ImVec2(px, py), ImVec2(px + pw, py + ph),
                      done ? (focused ? IM_COL32(60, 190, 90, 255) : IM_COL32(40, 150, 70, 255))
                           : (focused ? IM_COL32(200, 30, 36, 255) : IM_COL32(70, 72, 80, 255)),
                      ph * 0.5f);
    dl->AddText(ImVec2(px + 18.f, py + 8.f), IM_COL32(255, 255, 255, 240), action);
    ImGui::PopID();
    return pressed;
}

static void help_text(const char *s) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::Indent(14.f);
    ImGui::TextWrapped("%s", s);
    ImGui::Unindent(14.f);
    ImGui::PopStyleColor();
}

static void section_gap(void) { ImGui::Dummy(ImVec2(0, 10)); }

// ------------------------------------------------------------------ graphics

static void scale_label(char *out, size_t n, int s) {
    if (s == 1) snprintf(out, n, "1x  480x272  (%s)", T(S_RES_PSP));
    else snprintf(out, n, "%dx  %dx%d", s, 480 * s, 272 * s);
}

static void graphics_section(void) {
    int hh, dk;
    tkdr_switch_get_mode_scales(&hh, &dk);
    if (hh < 1) hh = 2;
    if (dk < 1) dk = 3;
    char v[64];
    scale_label(v, sizeof v, hh);
    if (int d = option_row("hh", T(S_RES_HANDHELD), v)) {
        hh = hh + d > 3 ? 1 : hh + d < 1 ? 3 : hh + d;
        tkdr_switch_set_mode_scales(hh, dk);
        cfg_set("render_scale_handheld", std::to_string(hh));
    }
    scale_label(v, sizeof v, dk);
    if (int d = option_row("dk", T(S_RES_DOCK), v)) {
        dk = dk + d > 4 ? 1 : dk + d < 1 ? 4 : dk + d;
        tkdr_switch_set_mode_scales(hh, dk);
        cfg_set("render_scale_docked", std::to_string(dk));
    }
    help_text(T(S_RES_HELP));
    section_gap();
    const char *modes[3] = {T(S_PERF_OFF), T(S_PERF_FPS), T(S_PERF_FULL)};
    if (int d = option_row("perf", T(S_PERF), modes[s_fps_mode])) {
        s_fps_mode = (s_fps_mode + d + 3) % 3;
        cfg_set("show_fps", std::to_string(s_fps_mode));
    }
    help_text(T(S_PERF_HELP));
    section_gap();
    if (ImGui::Button(T(S_DEFAULTS))) {
        tkdr_switch_set_mode_scales(2, 3);
        s_fps_mode = 0;
        cfg_set("render_scale_handheld", "2");
        cfg_set("render_scale_docked", "3");
        cfg_set("show_fps", "0");
        notice(T(S_DEFAULTS_DONE));
    }
}

// ------------------------------------------------------------------ cheats

static bool dir_has_entries(const char *path) {
    DIR *d = opendir(path);
    if (!d) return false;
    bool any = false;
    struct dirent *e;
    while ((e = readdir(d)))
        if (e->d_name[0] != '.') { any = true; break; }
    closedir(d);
    return any;
}

static void cheats_section(bool first_frame) {
    if (first_frame) cheats_probe_log();
    // 100% save first: it is the one most players look for
    bool s100 = cfg_get("save_100", "0") == "1";
    if (toggle_row("save100", T(S_SAVE100), T(S_SAVE100_HELP), s100)) {
        s100 = !s100;
        cfg_set("save_100", s100 ? "1" : "0");
        if (s100) save100_install();  // built into the .nro: nothing to copy by hand
    }
    bool have = dir_has_entries("ms0/PSP/SAVEDATA_100");
    ImGui::Indent(14.f);
    if (s100 && have) ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.45f, 1.f), "%s", T(S_SAVE100_FOUND));
    else if (s100) ImGui::TextColored(ImVec4(1.f, 0.75f, 0.3f, 1.f), "%s", T(S_SAVE100_MISSING));
    ImGui::Unindent(14.f);
    ImGui::Separator();
    help_text(T(S_CHEATS_INTRO));
    section_gap();
    for (int i = 0; i < cheats_count(); i++) {
        const char *const *t = k_cheat_text[i][s_lang];
        bool done = cheats_is_applied(i);
        if (action_row(cheats_id(i), t[0], t[1], done ? T(S_ACTIVE) : T(S_APPLY), done)) {
            char msg[320];
            snprintf(msg, sizeof msg, cheats_apply(i) ? T(S_CHEAT_APPLIED) : T(S_CHEAT_NOT_HERE), t[0]);
            notice(msg);
        }
    }
}

// ------------------------------------------------------------------ saved data

struct SaveEntry {
    std::string dir, title, detail, date;
    uint64_t bytes = 0;
    GLuint tex = 0;
    int tw = 0, th = 0;
};
static std::vector<SaveEntry> s_saves;
static bool s_saves_loaded;
static int s_delete_idx = -1;

static void saves_free(void) {
    for (auto &e : s_saves)
        if (e.tex) glDeleteTextures(1, &e.tex);
    s_saves.clear();
    s_saves_loaded = false;
}

static std::string root_dir(void) { return savedata_root(); }

static void saves_scan(void) {
    saves_free();
    s_saves_loaded = true;
    std::string root = root_dir();
    DIR *d = opendir(root.c_str());
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        std::string path = root + "/" + de->d_name;
        struct stat st;
        if (stat(path.c_str(), &st) || !S_ISDIR(st.st_mode)) continue;
        SaveEntry e;
        e.dir = de->d_name;
        time_t newest = st.st_mtime;
        bool has_save = false;
        DIR *sd = opendir(path.c_str());
        struct dirent *f;
        while (sd && (f = readdir(sd))) {
            if (f->d_name[0] == '.') continue;
            std::string fp = path + "/" + f->d_name;
            struct stat fs;
            if (stat(fp.c_str(), &fs)) continue;
            e.bytes += (uint64_t)fs.st_size;
            if (fs.st_mtime > newest) newest = fs.st_mtime;
            if (!strcasecmp(f->d_name, "TITLE.TXT") || !strcasecmp(f->d_name, "PARAM.SFO") ||
                !strcasecmp(f->d_name, "SFOPARAM.BIN"))
                has_save = true;
        }
        if (sd) closedir(sd);
        if (!has_save) continue;  // the game data install folder is not a save
        FILE *t = fopen((path + "/TITLE.TXT").c_str(), "r");
        if (t) {
            char l[3][160] = {{0}};
            for (int k = 0; k < 3 && fgets(l[k], sizeof l[k], t); k++) l[k][strcspn(l[k], "\r\n")] = 0;
            fclose(t);
            e.title = l[1][0] ? l[1] : l[0];
            e.detail = l[2][0] ? l[2] : (l[1][0] ? l[0] : "");
        }
        if (e.title.empty()) e.title = e.dir;
        char db[64];
        struct tm tmv;
        localtime_r(&newest, &tmv);
        strftime(db, sizeof db, "%d/%m/%Y  %H:%M", &tmv);
        e.date = db;
        int w, h, n;
        unsigned char *px = stbi_load((path + "/ICON0.PNG").c_str(), &w, &h, &n, 4);
        if (px) {
            glGenTextures(1, &e.tex);
            glBindTexture(GL_TEXTURE_2D, e.tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
            e.tw = w;
            e.th = h;
            stbi_image_free(px);
        }
        s_saves.push_back(e);
    }
    closedir(d);
    std::sort(s_saves.begin(), s_saves.end(), [](const SaveEntry &a, const SaveEntry &b) { return a.date > b.date; });
}

static bool remove_tree(const std::string &path) {
    DIR *d = opendir(path.c_str());
    if (!d) return false;
    struct dirent *de;
    bool ok = true;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        std::string p = path + "/" + de->d_name;
        struct stat st;
        if (!stat(p.c_str(), &st) && S_ISDIR(st.st_mode)) ok = remove_tree(p) && ok;
        else ok = (unlink(p.c_str()) == 0) && ok;
    }
    closedir(d);
    return (rmdir(path.c_str()) == 0) && ok;
}

static void saves_section(bool first_frame) {
    if (first_frame || !s_saves_loaded) saves_scan();
    if (s_save100_boot) help_text(T(S_SAVES_USING_100));
    help_text(T(S_SAVES_INTRO));
    section_gap();
    if (s_saves.empty()) {
        ImGui::Indent(14.f);
        ImGui::TextDisabled("%s", T(S_SAVES_EMPTY));
        ImGui::Unindent(14.f);
    }
    const float ih = 80.f, iw = 144.f;  // PSP save icon size
    for (size_t i = 0; i < s_saves.size(); i++) {
        SaveEntry &e = s_saves[i];
        ImGui::PushID((int)i);
        float w = ImGui::GetContentRegionAvail().x, h = ih + 20.f;
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##save", false, 0, ImVec2(w, h))) {
            s_delete_idx = (int)i;
            ImGui::OpenPopup("delete");
        }
        ImDrawList *dl = ImGui::GetWindowDrawList();
        ImVec2 ip(p.x + 10.f, p.y + 10.f);
        if (e.tex) dl->AddImage((ImTextureID)(intptr_t)e.tex, ip, ImVec2(ip.x + iw, ip.y + ih));
        else dl->AddRectFilled(ip, ImVec2(ip.x + iw, ip.y + ih), IM_COL32(40, 42, 50, 255), 6.f);
        float tx = ip.x + iw + 18.f;
        dl->AddText(ImVec2(tx, p.y + 12.f), ImGui::GetColorU32(ImGuiCol_Text), e.title.c_str());
        if (!e.detail.empty())
            dl->AddText(ImVec2(tx, p.y + 16.f + ImGui::GetFontSize()), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                        e.detail.c_str());
        char meta[96];
        snprintf(meta, sizeof meta, "%s    %llu KB", e.date.c_str(), (unsigned long long)((e.bytes + 1023) / 1024));
        dl->AddText(ImVec2(tx, p.y + 20.f + ImGui::GetFontSize() * 2.f), IM_COL32(255, 210, 90, 255), meta);
        if (ImGui::BeginPopupModal("delete", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
            if (s_font_big) ImGui::PushFont(s_font_big);
            ImGui::TextUnformatted(T(S_SAVES_DELETE_Q));
            if (s_font_big) ImGui::PopFont();
            ImGui::TextUnformatted(e.title.c_str());
            ImGui::TextDisabled("%s", T(S_SAVES_DELETE_WARN));
            ImGui::Dummy(ImVec2(0, 8));
            // Cancel is the default: an accidental A press never deletes
            if (ImGui::Button(T(S_CANCEL), ImVec2(220, 0)) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight)) {
                s_delete_idx = -1;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SetItemDefaultFocus();
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.70f, 0.10f, 0.12f, 1.f));
            if (ImGui::Button(T(S_DELETE), ImVec2(220, 0)) && s_delete_idx == (int)i) {
                std::string path = root_dir() + "/" + e.dir;
                bool ok = remove_tree(path);
                fprintf(stderr, "[MENU] delete save %s: %s\n", path.c_str(), ok ? "ok" : strerror(errno));
                notice(ok ? T(S_SAVES_DELETED) : T(S_SAVES_FAILED));
                s_delete_idx = -1;
                s_saves_loaded = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopStyleColor();
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
}

// ------------------------------------------------------------------ language

static void language_section(void) {
    if (int d = option_row("ml", T(S_MENU_LANG), k_menu_lang_names[s_lang])) {
        s_lang = (s_lang + d + L_N) % L_N;
        cfg_set("menu_language", k_menu_lang_codes[s_lang]);
    }
    int g = game_lang_index();
    if (int d = option_row("gl", T(S_GAME_LANG), k_game_lang_names[g])) {
        g = (g + d + N_GAME_LANG) % N_GAME_LANG;
        cfg_set("language", k_game_lang_codes[g]);
    }
    section_gap();
    help_text(T(S_RESTART_NOTE));
}

// ------------------------------------------------------------------ about

static void about_section(void) {
    if (s_font_big) ImGui::PushFont(s_font_big);
    ImGui::TextUnformatted("Undisputed10NX");
    if (s_font_big) ImGui::PopFont();
    ImGui::TextWrapped("%s", T(S_ABOUT_TEXT));
    section_gap();
    ImGui::TextWrapped("%s", T(S_ABOUT_ZR));
    section_gap();
#ifdef TKDR_BUILD_ID
    ImGui::TextDisabled("%s: %s", T(S_BUILD), TKDR_BUILD_ID);
#endif
    ImGui::TextDisabled("github.com/MisterARP/Undisputed10NX");
}

// ------------------------------------------------------------------ window

void ufc_menu_draw(bool *open, int tab_step, bool back_pressed) {
    static int last_frame = -10;
    bool opening = *open && ImGui::GetFrameCount() - last_frame > 1;  // not drawn on the previous frame
    if (*open) last_frame = ImGui::GetFrameCount();
    bool popup_was_open = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    if (!*open) {
        if (s_saves_loaded) saves_free();
        return;
    }
    static const Str k_sections[] = {S_TAB_GFX, S_TAB_CHEATS, S_TAB_SAVES, S_TAB_LANG, S_TAB_ABOUT};
    const int n_sec = 5;
    static int last_section = -1;
    if (tab_step) s_section = (s_section + tab_step + n_sec) % n_sec;
    bool section_changed = s_section != last_section || opening;
    last_section = s_section;

    // restart notice: a change marked * that differs from how the game started
    s_restart_pending = game_lang_index() != s_game_lang_boot || (cfg_get("save_100", "0") == "1") != (s_save100_boot != 0);

    ImGuiIO &io = ImGui::GetIO();
    ImVec2 ds = io.DisplaySize;
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), ds, IM_COL32(0, 0, 0, 150));
    ImVec2 size(ds.x * 0.78f, ds.y * 0.86f);
    ImGui::SetNextWindowPos(ImVec2((ds.x - size.x) * 0.5f, (ds.y - size.y) * 0.5f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    if (opening) ImGui::SetNextWindowFocus();
    ImGuiWindowFlags wf = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                          ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar;
    if (ImGui::Begin("##ufc_menu", nullptr, wf)) {
        ImDrawList *dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos();
        // header: title, paused badge
        if (s_font_big) ImGui::PushFont(s_font_big);
        ImGui::TextUnformatted(T(S_TITLE));
        if (s_font_big) ImGui::PopFont();
        {
            const char *pz = T(S_PAUSED);
            ImVec2 ts = ImGui::CalcTextSize(pz);
            float x = wp.x + size.x - ts.x - 52.f, y = wp.y + 26.f;
            dl->AddRectFilled(ImVec2(x - 14, y - 6), ImVec2(x + ts.x + 14, y + ts.y + 6), IM_COL32(200, 30, 36, 255), 16.f);
            dl->AddText(ImVec2(x, y), IM_COL32(255, 255, 255, 255), pz);
        }
        // section bar (L / R)
        ImGui::Dummy(ImVec2(0, 4));
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            float x = p.x;
            const char *lh = "\xEE\x82\xA4";
            dl->AddText(ImVec2(x, p.y + 6.f), ImGui::GetColorU32(ImGuiCol_TextDisabled), lh);
            x += ImGui::CalcTextSize(lh).x + 16.f;
            for (int i = 0; i < n_sec; i++) {
                const char *name = T(k_sections[i]);
                ImVec2 ts = ImGui::CalcTextSize(name);
                ImVec2 a(x, p.y), b(x + ts.x + 32.f, p.y + ts.y + 14.f);
                if (i == s_section) dl->AddRectFilled(a, b, IM_COL32(200, 30, 36, 255), 18.f);
                dl->AddText(ImVec2(x + 16.f, p.y + 7.f),
                            i == s_section ? IM_COL32(255, 255, 255, 255) : ImGui::GetColorU32(ImGuiCol_TextDisabled), name);
                x = b.x + 8.f;
            }
            dl->AddText(ImVec2(x + 8.f, p.y + 6.f), ImGui::GetColorU32(ImGuiCol_TextDisabled), "\xEE\x82\xA5");
            ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() + 18.f));
        }
        ImGui::Separator();
        // content
        float footer = ImGui::GetFontSize() * 3.f + 56.f;
        if (section_changed) ImGui::SetNextWindowFocus();
        char cid[16];
        snprintf(cid, sizeof cid, "##sec%d", s_section);
        if (ImGui::BeginChild(cid, ImVec2(0, -footer), ImGuiChildFlags_NavFlattened, 0)) {
            switch (s_section) {
            case 0: graphics_section(); break;
            case 1: cheats_section(section_changed); break;
            case 2: saves_section(section_changed); break;
            case 3: language_section(); break;
            default: about_section(); break;
            }
        }
        ImGui::EndChild();
        // footer: restart notice and button hints
        ImGui::Separator();
        if (!s_notice.empty() && now_s() < s_notice_until) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.45f, 0.85f, 0.45f, 1.f));
            ImGui::TextWrapped("%s", s_notice.c_str());
            ImGui::PopStyleColor();
        }
        else if (s_restart_pending) ImGui::TextColored(ImVec4(1.f, 0.75f, 0.3f, 1.f), "%s", T(S_RESTART_PENDING));
        else ImGui::NewLine();
        char hints[256];
        snprintf(hints, sizeof hints, "\xEE\x82\xA0 %s     \xEE\x82\xA1 %s     \xEE\x82\xA4\xEE\x82\xA5 %s     \xEE\x82\xA7 %s",
                 s_section == 0 || s_section == 3 ? T(S_HINT_CHANGE) : T(S_HINT_SELECT), T(S_HINT_CLOSE),
                 T(S_HINT_SECTION), T(S_HINT_CLOSE));
        ImVec2 hs = ImGui::CalcTextSize(hints);
        dl->AddText(ImVec2(wp.x + size.x - hs.x - 30.f, wp.y + size.y - hs.y - 22.f),
                    ImGui::GetColorU32(ImGuiCol_TextDisabled), hints);
    }
    ImGui::End();
    // B closes the menu (inside the delete question it only answers "cancel")
    if (back_pressed && !popup_was_open) *open = false;
}

#endif  // __SWITCH__
