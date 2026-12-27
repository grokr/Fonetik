// personal_learning_test.cpp - checks that corrections given to spellr_learn change the ranking of
// OTHER words with the same slip, that a correction to an unrelated word teaches nothing, and that a
// correction can be taken back (a new choice for the same typo).
//   make learning-test        needs data/ ; exit code 0 = all passed
#include <cstdio>
#include <string>

extern "C" {
	int spellr_init(const char *);
	const char *spellr_check(const char *, int);
	int spellr_learn(const char *, const char *);
	int spellr_reload_settings();
	void spellr_shutdown();
}

static int failures = 0;

static std::string first(const char *typo)
{
	const std::string s = spellr_check(typo, 5), key = "\"suggestions\":[{\"w\":\"";
	const size_t a = s.find(key);
	if (a == std::string::npos) return "(none)";
	return s.substr(a + key.size(), s.find('"', a + key.size()) - a - key.size());
}

static void expect(const char *what, const std::string &got, const std::string &want)
{
	printf("%-46s %-10s %s\n", what, got.c_str(), got == want ? "ok" : ("FAILED, expected " + want).c_str());
	if (got != want) ++failures;
}

int main(int argc, char **argv)
{
	if (argc < 2 || spellr_init(argv[1]) != 0) { fprintf(stderr, "usage: personal_learning_test DATA_DIR\n"); return 2; }
	const char *probe[][2] = { {"fones", "phones"}, {"grafs", "graphs"}, {"fase", "phase"} };
	const char *habit[][2] = { {"foto", "photo"}, {"alfabet", "alphabet"}, {"dolfin", "dolphin"}, {"elefant", "elephant"},
		{"grafic", "graphic"}, {"trofy", "trophy"}, {"profet", "prophet"}, {"orfan", "orphan"} };
	std::string before[3];
	for (int i = 0; i < 3; ++i) { before[i] = first(probe[i][0]); printf("before: %s -> %s\n", probe[i][0], before[i].c_str()); }
	spellr_learn("zzkq", "however");
	for (int i = 0; i < 3; ++i) expect("an unrelated word teaches nothing", first(probe[i][0]), before[i]);
	for (auto &h : habit) spellr_learn(h[0], h[1]);
	for (int i = 0; i < 2; ++i) expect("f for ph learned from other words", first(probe[i][0]), probe[i][1]);
	// "false" and "face" are just as likely for "fase": being offered is enough
	const bool offered = std::string(spellr_check("fase", 5)).find("\"phase\"") != std::string::npos;
	expect("f for ph: phase is offered for fase", offered ? "yes" : "no", "yes");
	spellr_reload_settings();
	expect("kept when the settings are reloaded", first("fones"), "phones");
	expect("a learned correction itself is first", first("dolfin"), "dolphin");
	expect("other typos stay as they were: recieve", first("recieve"), "receive");
	expect("other typos stay as they were: freind", first("freind"), "friend");
	for (auto &h : habit) spellr_learn(h[0], "however");
	for (int i = 0; i < 3; ++i) expect("corrections taken back", first(probe[i][0]), before[i]);
	spellr_shutdown();
	return failures ? 1 : 0;
}
