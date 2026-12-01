// the menu's language lookup (lang.cpp) on the shipped translations: the button names printed on the handheld
// (START, SELECT on the key caps) stay as they are, while other text the code writes in capitals still takes its
// line's translation (lang-test <dir of the .tsv files>; tests/run.sh runs it)
#include "lang.h"
#include <cstdio>
#include <string>
#include <cstdlib>
#include <unistd.h>
namespace lang = banana::lang;
static int fails;
static void expect(const std::string& got, const std::string& want, const char* what)
{
	if (got != want) { fprintf(stderr, "FAIL %s: \"%s\", not \"%s\"\n", what, got.c_str(), want.c_str()); fails++; }
}
int main(int argc, char** argv)
{
	if (argc < 2) { fprintf(stderr, "usage: lang-test <lang dir>\n"); return 2; }
	const char* langs[] = { "fi", "it", "ru", "zh-cn" };
	for (const char* code : langs)
	{
		if (!lang::load(argv[1], code, { "menu", "settings", "systems" }) || !lang::active())
		{ fprintf(stderr, "FAIL %s: not loaded\n", code); fails++; continue; }
		std::string c = code;
		// the key caps: the button's name as printed on the device (a chip "START  Settings")
		expect(lang::tr("START"), "START", (c + ": the START key cap").c_str());
		expect(lang::tr("SELECT"), "SELECT", (c + ": the SELECT key cap").c_str());
		// the line itself still translates ("Start" on a button's label)
		expect(lang::tr("Start") == "Start" ? "untranslated" : "translated", "translated", (c + ": Start").c_str());
	}
	// a capitals line with no line of its own still takes the same line's translation in another case (4a67ccc)
	lang::load(argv[1], "fi", { "menu", "settings", "systems" });
	expect(lang::tr("RESUME"), "Jatka", "fi: RESUME (capitals) as Resume");
	expect(lang::tr("Settings"), "Asetukset", "fi: Settings");
	// a partial translation (P-4): a sentence with no line of its own stays whole English, never English with a
	// word of the file swapped in ("Your juego pauses", "Quit juego" through "{n} game"), and pieces shown joined
	// are all translated or none
	{
		char dir[] = "/tmp/lang-partial-XXXXXX";
		if (!mkdtemp(dir)) { fprintf(stderr, "FAIL partial: no temp dir\n"); return 1; }
		std::string d = dir;
		FILE* f = fopen((d + "/xp.tsv").c_str(), "w");
		fputs("#: language = Partial\nsettings\t\tgame\tjuego\nsettings\t\t{n} game\t{n} juego\nsettings\t\t{n} games\t{n} juegos\n"
			"settings\t\tYour game\tTu juego\nsettings\t\tLast played: {game}\tJugado: {game}\nsettings\t\tConnected\tConectado\n", f);
		fclose(f);
		lang::load(d, "xp", { "settings" });
		expect(lang::tr("Quit game"), "Quit game", "partial: Quit game (no line: whole English)");
		expect(lang::tr("Your game pauses."), "Your game pauses.", "partial: an untranslated sentence");
		expect(lang::tr("3 game"), "3 juego", "partial: {n} game with a number");
		expect(lang::tr("12 games"), "12 juegos", "partial: {n} games with a number");
		expect(lang::tr("Last played: Peel Quest"), "Jugado: Peel Quest", "partial: a name's placeholder");
		auto both = lang::trAll({ "Connected", "Controller" });
		expect(both[0] + "|" + both[1], "Connected|Controller", "partial: joined pieces, one untranslated: both English");
		auto all = lang::trAll({ "Connected", "game", "..." });
		expect(all[0] + "|" + all[1] + "|" + all[2], "Conectado|juego|...", "partial: joined pieces, all translated");
		remove((d + "/xp.tsv").c_str());
		rmdir(dir);
	}
	lang::load(argv[1], "en", {});
	expect(lang::tr("START"), "START", "en: START");
	if (!fails) fprintf(stderr, "lang-test: all passed\n");
	return fails ? 1 : 0;
}
