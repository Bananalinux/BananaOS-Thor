// ra_probe: ra_browse.h from the command line, for checking the game identification and the server's answers on a
// device: ra_probe DATA SYSTEM FILE... (DATA: the menu's data folder, its accounts.conf; the cache in DATA/ra).
// Prints each file's hash, game id, earned / total, points and how many badges.
#include "ra_browse.h"
#include <cstdio>
#include <string>
#include <unistd.h>
int main(int argc, char** argv)
{
	if (argc < 4) { fprintf(stderr, "ra_probe DATA SYSTEM FILE...\n"); return 2; }
	banana::ra::configure(argv[1]);
	if (!banana::ra::enabled()) { fprintf(stderr, "no ra_user / ra_webkey in %s/accounts.conf\n", argv[1]); return 1; }
	const std::string sys = argv[2];
	const int console = banana::ra::consoleOf(sys);
	int known = 0;
	for (int i = 3; i < argc; i++)
	{
		banana::RaGame g;
		for (int t = 0; t < 600; t++) { g = banana::ra::lookup(argv[i], sys); if (g.state != banana::RaGame::WORKING) break; usleep(100000); }
		if (g.state == banana::RaGame::OK) known++;
		printf("%s\t%s\tgame %d\t%d/%d\t%d/%d pts\t%zu badges\n", banana::ra::hashFile(argv[i], console).c_str(),
			   g.state == banana::RaGame::OK ? "ok" : g.state == banana::RaGame::NO_SET ? "none" : "?", g.gameId, g.earned, g.total,
			   g.pointsEarned, g.points, g.badges.size());
	}
	printf("%d of %d identified\n", known, argc - 3);
	return 0;
}
