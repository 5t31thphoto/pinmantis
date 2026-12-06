// Exports every sound the game makes, rendered by the real synth, as WAV stems named for
// what each one is supposed to sound like. Build + run: tools/host/export_sounds.sh out_dir
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "../../src/engine/audio.h"

struct Ev { uint8_t id; float amp; uint16_t delay; uint8_t param = 0; };
struct Stem { std::string name; std::vector<Ev> evs; float roll = 0; int rollSurf = 0; float seconds = 0; std::string what; };

static std::string OUT;
static FILE *INDEX;

static void writeWav(const std::string &path, const std::vector<int16_t> &s) {
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) { perror(path.c_str()); exit(1); }
  uint32_t n = (uint32_t)s.size(), rate = SYNTH_RATE, bytes = n * 2;
  auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
  auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
  fwrite("RIFF", 1, 4, f); w32(36 + bytes); fwrite("WAVEfmt ", 1, 8, f);
  w32(16); w16(1); w16(1); w32(rate); w32(rate * 2); w16(2); w16(16);
  fwrite("data", 1, 4, f); w32(bytes);
  fwrite(s.data(), 2, n, f);
  fclose(f);
}

static void render(const TableVoice &tv, const std::string &dir, const Stem &st) {
  static Synth sy;
  sy.init(SYNTH_RATE);
  sy.setTable(tv);
  for (const Ev &e : st.evs) sy.post(e.id, e.amp, e.param, e.delay);
  sy.setRoll(st.roll, 0, (uint8_t)st.rollSurf);
  float secs = st.seconds > 0 ? st.seconds : 3.5f;
  int total = (int)(secs * SYNTH_RATE);
  std::vector<int16_t> buf(total);
  for (int i = 0; i < total; i += 256) sy.render(buf.data() + i, (total - i) < 256 ? total - i : 256);
  if (st.seconds <= 0) {   // one-shots: trim the silent tail (keep 40 ms after the last sound)
    int last = 0;
    for (int i = 0; i < total; i++) if (abs(buf[i]) > 40) last = i;
    buf.resize(last + SYNTH_RATE / 25 < total ? last + SYNTH_RATE / 25 : total);
    for (int k = 0; k < 160 && k < (int)buf.size(); k++) buf[buf.size() - 1 - k] = (int16_t)(buf[buf.size() - 1 - k] * (k / 160.0f));
  }
  std::string path = OUT + "/" + dir + "/" + st.name + ".wav";
  writeWav(path, buf);
  fprintf(INDEX, "%s/%s.wav,\"%s\"\n", dir.c_str(), st.name.c_str(), st.what.c_str());
}


// a short scripted stretch of play on one table, rolling speed changing as it goes, so the
// pieces can be heard together the way they meet in a game
static void demo(const TableVoice &tv, const std::string &dir, const std::string &name) {
  static Synth sy;
  sy.init(SYNTH_RATE);
  sy.setTable(tv);
  struct At { float t; uint8_t id; float amp; uint8_t param; };
  const At script[] = {
    {0.0f, S_JINGLE_START, 0.9f, 0}, {1.6f, S_PLUNGER_PULL, 0.7f, 0}, {2.3f, S_LAUNCH, 0.9f, 0},
    {2.9f, S_GATE, 0.7f, 0}, {3.2f, S_POP, 0.9f, 0}, {3.35f, S_POP, 0.8f, 0}, {3.55f, S_POP, 0.85f, 0},
    {3.9f, S_ROLLOVER, 0.6f, 0}, {4.3f, S_RUBBER, 0.6f, 0}, {4.6f, S_SLING, 0.9f, 0}, {4.9f, S_FLIP_UP, 1.0f, 0},
    {4.93f, S_FLIP_HIT, 0.9f, 0}, {5.1f, S_FLIP_DN, 0.8f, 0}, {5.5f, S_SPIN, 0.8f, 10}, {6.0f, S_TARGET, 0.7f, 0},
    {6.1f, S_JINGLE_SHORT, 0.8f, 0}, {6.7f, S_POCKET, 0.8f, 0}, {7.9f, S_KICKOUT, 0.9f, 0}, {8.3f, S_WOOD, 0.7f, 0},
    {8.6f, S_DROP, 0.8f, 0}, {8.8f, S_JINGLE_AWARD, 0.8f, 0}, {10.2f, S_METAL, 0.6f, 0}, {11.6f, S_WOOD, 0.6f, 0},
    {12.2f, S_DRAIN, 1.0f, 0}, {13.4f, S_JINGLE_OVER, 0.9f, 0},
  };
  // rolling: {time, speed, surface}
  const float roll[][3] = {{0, 0, 0}, {2.3f, 1300, 1}, {2.9f, 900, 0}, {4.9f, 400, 0}, {5.0f, 1400, 0}, {6.7f, 0, 0},
                           {7.9f, 800, 0}, {8.9f, 900, 2}, {10.2f, 700, 0}, {12.2f, 0, 0}};
  const int nr = sizeof(roll) / sizeof(roll[0]);
  int total = 16 * SYNTH_RATE, si = 0;
  std::vector<int16_t> buf(total);
  for (int i = 0; i < total; i += 256) {
    float t = (float)i / SYNTH_RATE;
    while (si < (int)(sizeof(script) / sizeof(script[0])) && script[si].t <= t) { sy.post(script[si].id, script[si].amp, script[si].param); si++; }
    float sp = 0; int surf = 0;
    for (int k = 0; k < nr; k++) if (roll[k][0] <= t) {
      surf = (int)roll[k][2];
      if (k + 1 < nr && roll[k + 1][2] == roll[k][2]) {
        float u = (t - roll[k][0]) / (roll[k + 1][0] - roll[k][0]);
        sp = roll[k][1] + (roll[k + 1][1] - roll[k][1]) * (u > 1 ? 1 : u);
      } else sp = roll[k][1];
    }
    sy.setRoll(sp, 0, (uint8_t)surf);
    sy.render(buf.data() + i, (total - i) < 256 ? total - i : 256);
  }
  writeWav(OUT + "/" + dir + "/" + name + ".wav", buf);
  fprintf(INDEX, "%s/%s.wav,\"%s\"\n", dir.c_str(), name.c_str(), "16 s of scripted play on this table: launch, bumpers, flipper, spinner, cup, kickout, wire ramp, drain, jingles");
}

static Stem one(const char *name, uint8_t id, float amp, const char *what) { Stem s; s.name = name; s.evs.push_back({id, amp, 0}); s.what = what; return s; }

int main(int argc, char **argv) {
  OUT = argc > 1 ? argv[1] : "/tmp/stems";
  INDEX = fopen((OUT + "/INDEX.csv").c_str(), "w");
  if (!INDEX) { perror("index"); return 1; }
  fprintf(INDEX, "file,what it is in the game\n");

  // ---------------- shared foley (rendered on the default cabinet) ----------------
  std::vector<Stem> shared = {
    one("ball_hits_wood_wall_knock_soft", S_WOOD, 0.35f, "ball against a wooden wall, soft"),
    one("ball_hits_wood_wall_knock_hard", S_WOOD, 1.0f, "ball against a wooden wall, hard"),
    one("ball_hits_steel_guide_tick_soft", S_METAL, 0.35f, "ball against a metal guide or rail, soft"),
    one("ball_hits_steel_guide_tick_hard", S_METAL, 1.0f, "ball against a metal guide or rail, hard"),
    one("ball_hits_rubber_post_soft_thup_soft", S_RUBBER, 0.35f, "ball against a rubber post or ring, soft"),
    one("ball_hits_rubber_post_soft_thup_hard", S_RUBBER, 1.0f, "ball against a rubber post or ring, hard"),
    one("ball_clacks_ball_soft", S_CLACK, 0.4f, "two balls touching, soft"),
    one("ball_clacks_ball_hard", S_CLACK, 1.0f, "two balls knocking together, hard"),
    one("flipper_coil_fires_thwack", S_FLIP_UP, 1.0f, "flipper button pressed"),
    one("flipper_drops_back_clunk", S_FLIP_DN, 1.0f, "flipper released"),
    one("flipper_smacks_ball_rubber_light", S_FLIP_HIT, 0.4f, "moving flipper hits the ball, light"),
    one("flipper_smacks_ball_rubber_full", S_FLIP_HIT, 1.0f, "moving flipper hits the ball, full"),
    one("slingshot_kicker_snaps_rubber_twang", S_SLING, 0.9f, "wall kicker / slingshot fires"),
    one("pop_bumper_thoomp", S_POP, 0.9f, "pop bumper kicks the ball"),
    one("scoop_kicks_ball_out_coil_clunk", S_KICKOUT, 0.9f, "scoop / saucer kicks the ball back out"),
    one("ball_drops_into_scoop_cup_rattle", S_POCKET, 0.7f, "ball caught by a scoop / saucer, rattles in the cup"),
    one("standup_target_plastic_tok", S_TARGET, 0.7f, "standup target hit"),
    one("drop_target_falls_clack_thunk", S_DROP, 0.8f, "drop target knocked down"),
    one("rollover_switch_tick", S_ROLLOVER, 0.6f, "ball rolls over a lane switch"),
    one("one_way_gate_wire_flap", S_GATE, 0.8f, "one-way wire gate swings"),
    one("ball_drops_onto_wire_ramp_clank", S_WIRE_IN, 0.8f, "ball enters a wireform ramp"),
    one("ball_drains_rolls_into_trough", S_DRAIN, 1.0f, "ball lost down the drain"),
    one("plunger_pulled_spring_creak", S_PLUNGER_PULL, 0.7f, "plunger pulled back"),
    one("plunger_launches_ball_thwack_soft", S_LAUNCH, 0.55f, "plunger released, soft pull"),
    one("plunger_launches_ball_thwack_full", S_LAUNCH, 1.0f, "plunger released, full pull"),
    one("knocker_bang", S_KNOCKER, 1.0f, "knocker: special, extra ball, big award"),
    one("cabinet_nudged_bump", S_NUDGE, 0.9f, "player shoves the cabinet"),
    one("menu_cursor_tick", S_UI_MOVE, 1.0f, "menu move"),
    one("menu_select_confirm", S_UI_OK, 1.0f, "menu select"),
  };
  {
    Stem s; s.name = "ball_rolls_on_wood_playfield_loop_slow"; s.roll = 350; s.rollSurf = 0; s.seconds = 2.0f; s.what = "rolling ball, slow"; shared.push_back(s);
    s.name = "ball_rolls_on_wood_playfield_loop_fast"; s.roll = 1300; s.what = "rolling ball, fast"; shared.push_back(s);
    s.name = "ball_rolls_in_steel_shooter_lane_loop"; s.roll = 900; s.rollSurf = 1; s.what = "rolling up the metal shooter lane"; shared.push_back(s);
    s.name = "ball_rolls_on_wire_ramp_loop"; s.roll = 850; s.rollSurf = 2; s.what = "riding a wire ramp"; shared.push_back(s);
  }
  for (const Stem &s : shared) render(TV_PLYWOOD, "shared", s);
  {   // spinner as the game plays it: the flap whirring round and slowing
    Stem s; s.name = "spinner_flap_whirs_and_slows"; s.what = "spinner after a fast shot";
    s.evs.push_back({S_SPIN, 0.8f, 0, 12});
    render(TV_PLYWOOD, "shared", s);
  }

  // ---------------- each table: its cabinet impacts, chimes and jingles ----------------
  struct T { const char *prefix; const TableVoice *tv; };
  T tables[] = {{"testlab", &TV_PLYWOOD}, {"pixelprey", &TV_ARCADE}, {"breakshot", &TV_SLATE}, {"backnine", &TV_GREEN}, {"strike", &TV_LANE},
                {"royal", &TV_CASINO}, {"twentyone", &TV_CARDROOM}, {"legend", &TV_STONE}, {"tower", &TV_TOWER}};
  for (const T &t : tables) {
    std::string p = t.prefix;
    std::vector<Stem> st = {
      one((p + "_ball_hits_wood_knock_with_cabinet_thump").c_str(), S_WOOD, 0.8f, "a hit on this table, with its cabinet's thump"),
      one((p + "_ball_hits_rubber_with_cabinet_thump").c_str(), S_RUBBER, 0.8f, "rubber hit on this table, with its cabinet's thump"),
      one((p + "_ball_hits_metal_with_cabinet_thump").c_str(), S_METAL, 0.8f, "metal hit on this table, with its cabinet's thump"),
      one((p + "_ball_drains_knocks_down_trough").c_str(), S_DRAIN, 1.0f, "ball lost down the drain on this table"),
      one((p + "_pop_bumper_with_cabinet").c_str(), S_POP, 0.9f, "pop bumper on this table"),
      one((p + "_ball_drops_in_cup").c_str(), S_POCKET, 0.8f, "ball drops into a cup / pocket / scoop on this table"),
      one((p + "_jingle_game_start").c_str(), S_JINGLE_START, 0.9f, "game start"),
      one((p + "_jingle_award_short").c_str(), S_JINGLE_SHORT, 0.8f, "small award, ball saved"),
      one((p + "_jingle_award").c_str(), S_JINGLE_AWARD, 0.9f, "medium award"),
      one((p + "_jingle_jackpot").c_str(), S_JINGLE_BIG, 0.9f, "multiball, jackpot, big win"),
      one((p + "_jingle_game_over").c_str(), S_JINGLE_OVER, 0.9f, "game over"),
    };
    Stem r; r.name = p + "_ball_rolls_on_playfield_loop"; r.roll = 900; r.seconds = 2.0f; r.what = "rolling on this table's playfield"; st.push_back(r);
    for (const Stem &s : st) render(*t.tv, p, s);
    demo(*t.tv, p, p + "_gameplay_demo_16s");
  }

  // ---------------- table feature sounds, exactly as the game layers them today ----------------
  struct F { const char *dir; const TableVoice *tv; const char *name; std::vector<Ev> evs; const char *what; };
  std::vector<F> feats = {
    {"breakshot", &TV_SLATE, "breakshot_pool_balls_clack", {{S_CLACK, 0.8f, 0}}, "pool balls hitting each other"},
    {"breakshot", &TV_SLATE, "breakshot_ball_hits_felt_cushion", {{S_CUSHION, 0.8f, 0}}, "ball into a cloth cushion"},
    {"breakshot", &TV_SLATE, "breakshot_ball_drops_in_pocket_rattle", {{S_POCKET, 0.9f, 0}}, "ball pocketed"},
    {"breakshot", &TV_SLATE, "breakshot_two_in_one_shot_award", {{S_CLACK, 0.5f, 60}, {S_CLACK, 0.4f, 110}, {S_JINGLE_AWARD, 0.7f, 80}}, "combination pot award"},
    {"pixelprey", &TV_ARCADE, "pixelprey_invader_explodes", {{S_CLACK, 0.7f, 0}, {S_UI_MOVE, 0.6f, 30}}, "invader / any arcade piece destroyed"},
    {"pixelprey", &TV_ARCADE, "pixelprey_brick_cracks", {{S_CLACK, 0.6f, 0}}, "tough brick takes its first hit"},
    {"pixelprey", &TV_ARCADE, "pixelprey_mushroom_hit", {{S_RUBBER, 0.4f, 0}}, "mushroom hit"},
    {"pixelprey", &TV_ARCADE, "pixelprey_invaders_march_step", {{S_UI_MOVE, 0.18f, 0}}, "formation steps"},
    {"pixelprey", &TV_ARCADE, "pixelprey_shield_lost_alarm", {{S_TILT, 0.5f, 0}}, "enemies reach the ground line"},
    {"pixelprey", &TV_ARCADE, "pixelprey_smart_bomb_blast", {{S_KNOCKER, 1.0f, 0}}, "smart bomb"},
    {"backnine", &TV_GREEN, "backnine_ball_drops_in_cup_rattle", {{S_POCKET, 0.9f, 0}}, "holed"},
    {"backnine", &TV_GREEN, "backnine_ball_lips_out_clank", {{S_METAL, 0.4f, 0}}, "lip-out"},
    {"backnine", &TV_GREEN, "backnine_ball_splashes_in_water", {{S_DRAIN, 0.5f, 0}, {S_CUSHION, 0.6f, 40}}, "water hazard"},
    {"backnine", &TV_GREEN, "backnine_hole_in_one", {{S_POCKET, 0.9f, 0}, {S_JINGLE_BIG, 0.9f, 300}, {S_KNOCKER, 1.0f, 500}}, "hole in one"},
    {"strike", &TV_LANE, "strike_pin_knocked_single", {{S_WOOD, 0.8f, 0}, {S_CLACK, 0.5f, 25}}, "one pin falls"},
    {"strike", &TV_LANE, "strike_pins_strike_crash", {{S_WOOD, 0.9f, 0}, {S_CLACK, 0.6f, 20}, {S_WOOD, 0.7f, 45}, {S_CLACK, 0.5f, 70}, {S_WOOD, 0.6f, 100}, {S_CLACK, 0.4f, 140}}, "several pins at once (layered today)"},
    {"strike", &TV_LANE, "strike_ball_falls_into_pit_thump", {{S_DRAIN, 0.45f, 0}}, "roll ends"},
    {"strike", &TV_LANE, "strike_pinsetter_sweep", {{S_WOOD, 0.5f, 120}, {S_METAL, 0.4f, 300}}, "pinsetter sweeps and re-spots"},
    {"royal", &TV_CASINO, "royal_card_held_tap", {{S_UI_OK, 0.8f, 0}}, "card held"},
    {"royal", &TV_CASINO, "royal_card_released_tap", {{S_UI_MOVE, 0.8f, 0}}, "card released"},
    {"royal", &TV_CASINO, "royal_cards_dealt", {{S_UI_MOVE, 0.7f, 0}, {S_UI_MOVE, 0.6f, 60}}, "new hand dealt"},
    {"twentyone", &TV_CARDROOM, "twentyone_roulette_ball_drops_into_wheel", {{S_METAL, 0.9f, 0}}, "ramp drops the ball into the wheel"},
    {"legend", &TV_STONE, "legend_stone_head_swallows_ball", {{S_POCKET, 0.7f, 0}, {S_NUDGE, 0.8f, 60}}, "head scoop catch"},
    {"legend", &TV_STONE, "legend_bridge_cracks", {{S_WOOD, 0.9f, 0}}, "bridge ramp made"},
    {"legend", &TV_STONE, "legend_bridge_collapses_rumble", {{S_DRAIN, 1.0f, 0}, {S_WOOD, 1.0f, 80}, {S_CLACK, 0.8f, 160}}, "bridge falls"},
    {"legend", &TV_STONE, "legend_boulder_hits_ball_thud", {{S_NUDGE, 1.0f, 0}}, "ball hits the boulder"},
    {"legend", &TV_STONE, "legend_marble_hits_stone_wall", {{S_WOOD, 0.4f, 0}}, "labyrinth marble hits a wall"},
    {"legend", &TV_STONE, "legend_marble_falls_into_pit", {{S_DRAIN, 0.8f, 0}}, "lost in a pit"},
    {"tower", &TV_TOWER, "tower_ascend_to_next_floor", {{S_JINGLE_BIG, 0.9f, 0}, {S_KNOCKER, 0.8f, 200}}, "ball climbs to the next floor"},
    {"tower", &TV_TOWER, "tower_ball_falls_through_floor", {{S_DRAIN, 0.8f, 0}}, "drop to the floor below"},
    {"tower", &TV_TOWER, "tower_rune_stone_lit", {{S_JINGLE_SHORT, 0.8f, 0}}, "rune lit"},
  };
  for (const F &f : feats) { Stem s; s.name = f.name; s.evs = f.evs; s.what = f.what; render(*f.tv, f.dir, s); }
  fclose(INDEX);
  printf("done\n");
  return 0;
}
