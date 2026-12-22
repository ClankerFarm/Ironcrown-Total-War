// Hover, pause key and click cancelling, the window guards, the battle pause flag and army card
// grouping: the parts of these features that need neither macOS nor the game.
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "garrison.h"
#include "qol_features.h"

namespace {

using namespace mfmtw::qol;
namespace g = mfmtw::garrison;

ClickEdge Edge(ClickButton button, bool down, uint64_t t_ms) {
  ClickEdge e;
  e.button = button;
  e.down = down;
  e.t_ms = t_ms;
  return e;
}

void TestClientPixel() {
  assert(ClientPixel(1512, 3024, 1512) == 756);
  assert(ClientPixel(3023, 3024, 1512) == 1511);  // last pixel stays inside
  assert(ClientPixel(100, 1000, 1000) == 100);
  assert(ClientPixel(-3, 1000, 500) == -2);       // floors, never jumps to the other side
  assert(ClientPixel(77, 0, 500) == 77);          // unknown source size
  assert(ClientPixel(77, 1000, 0) == 77);
  assert(ClientPixel(77, 1000, 40000) == 77);
  assert(ClientPixel(100000, 1, 32767) == 32767);
}

void TestHover() {
  ClickRescue r;
  ClickEdge out;
  assert(!r.TakeHover(1000, &out));  // nothing noted

  ClickEdge hover = Edge(ClickButton::Left, false, 1000);
  hover.x = 5;
  r.NoteHover(hover);
  assert(!r.TakeHover(1010, &out));  // the real move may still arrive
  hover.t_ms = 1030;
  hover.x = 9;
  r.NoteHover(hover);
  assert(r.TakeHover(1040, &out) && out.x == 9);  // 40 ms since the first missed move
  assert(!r.TakeHover(1041, &out));               // handed out once

  hover.t_ms = 1050;
  r.NoteHover(hover);
  assert(r.TakeHover(1051, &out));  // still missing moves: no new wait
  hover.t_ms = 1200;
  r.NoteHover(hover);
  assert(!r.TakeHover(1210, &out));  // more than 100 ms later the wait applies again
  r.ClearHover();                    // the game got a real move
  assert(!r.TakeHover(1300, &out));

  hover.t_ms = 2000;
  r.NoteHover(hover);
  assert(!r.TakeHover(2300, &out));  // too old to be where the pointer is

  hover.t_ms = 3000;
  r.NoteHover(hover);
  r.NoteCocoa(Edge(ClickButton::Left, true, 3001));  // a click supersedes the hover
  assert(!r.TakeHover(3100, &out));
  hover.t_ms = 3100;
  r.NoteHover(hover);
  assert(r.pending() == 1 && !r.TakeHover(3150, &out));  // never overtakes a pending click
}

void TestCancelPendingPresses() {
  ClickRescue r;
  // Release of a press the game already has, then a whole new click.
  r.NoteCocoa(Edge(ClickButton::Left, false, 10));
  r.NoteCocoa(Edge(ClickButton::Left, true, 20));
  r.NoteCocoa(Edge(ClickButton::Left, false, 30));
  r.NoteCocoa(Edge(ClickButton::Right, true, 40));
  r.CancelPendingPresses();
  assert(r.pending() == 1);
  std::vector<ClickEdge> due;
  r.Tick(200, &due);
  r.Tick(216, &due);
  assert(due.size() == 1 && !due[0].down && due[0].t_ms == 10);
}

void TestPauseKeyRescue() {
  uint64_t late = 0;
  {
    PauseKeyRescue p;  // delivered normally
    p.NoteCocoa(1000);
    assert(!p.Tick(1050, &late));
    assert(p.OnCoreKeyDown(1060));
    assert(!p.Tick(1200, &late));
  }
  {
    PauseKeyRescue p;  // missing, rescued once, late original dropped once
    p.NoteCocoa(1000);
    assert(p.Tick(1095, &late) && late == 95);
    assert(!p.Tick(1200, &late));
    assert(!p.OnCoreKeyDown(1300));
    assert(p.OnCoreKeyDown(1310));
  }
  {
    PauseKeyRescue p;  // a new press after a rescue is never mistaken for the late one
    p.NoteCocoa(1000);
    assert(p.Tick(1090, &late));
    p.NoteCocoa(1300);
    assert(p.OnCoreKeyDown(1310));
  }
  {
    PauseKeyRescue p;  // suppression expires; stale presses are not replayed
    p.NoteCocoa(1000);
    assert(p.Tick(1090, &late));
    assert(p.OnCoreKeyDown(1690));
    p.NoteCocoa(5000);
    assert(!p.Tick(6001, &late));
  }
}

void TestWindowResizeGuard() {
  using Size = WindowResizeGuard::Size;
  const Size big{1512, 949};
  const Size small{1024, 640};
  {
    WindowResizeGuard w;
    assert(!w.ShouldSuppress(big, small, 10.0, true));
    assert(!w.ShouldSuppress(small, big, 10.1, true));
    assert(!w.ShouldSuppress(big, small, 10.2, true));
    assert(!w.ShouldSuppress(small, big, 10.3, true));
    assert(w.ShouldSuppress(big, small, 10.4, true));   // third shrink: a loop
    assert(w.ShouldSuppress(big, small, 11.0, true));   // still held off
    assert(!w.ShouldSuppress(big, small, 12.0, true));  // and then allowed again
  }
  {
    WindowResizeGuard w;  // the same steps, but slowly: a person
    double t = 10.0;
    for (int i = 0; i < 6; ++i, t += 1.0) {
      const bool shrink = i % 2 == 0;
      assert(!w.ShouldSuppress(shrink ? big : small, shrink ? small : big, t, true));
    }
  }
  {
    WindowResizeGuard w;  // live resize or a held button clears the count
    for (int i = 0; i < 4; ++i) {
      const bool shrink = i % 2 == 0;
      assert(!w.ShouldSuppress(shrink ? big : small, shrink ? small : big, 10.0 + i * 0.1, true));
    }
    assert(!w.ShouldSuppress(big, small, 10.4, false));
    assert(!w.ShouldSuppress(big, small, 10.5, true));
  }
  {
    WindowResizeGuard w;  // small steps and one-dimension changes never count
    for (int i = 0; i < 10; ++i) {
      assert(!w.ShouldSuppress(big, {1500, 940}, 10.0 + i * 0.01, true));
      assert(!w.ShouldSuppress(big, {1024, 949}, 10.0 + i * 0.01, true));
    }
  }
}

void TestStuckFrameStateGuard() {
  StuckFrameStateGuard s;
  assert(!s.Update(kFrameStateLiveDrag, true, false, 1.0));   // really dragging
  assert(!s.Update(kFrameStateLiveDrag, false, false, 2.0));  // just released
  assert(!s.Update(kFrameStateLiveDrag, false, false, 2.3));
  assert(s.Update(kFrameStateLiveDrag, false, false, 2.4));
  assert(!s.Update(kFrameStateIdle, false, false, 2.5));
  assert(!s.Update(kFrameStateLiveResize, false, true, 3.0));  // AppKit is still resizing
  assert(!s.Update(kFrameStateLiveResize, false, true, 9.0));
  assert(!s.Update(kFrameStateLiveResize, false, false, 9.1));
  assert(!s.Update(kFrameStateLiveResize, true, false, 9.3));  // button down again: start over
  assert(!s.Update(kFrameStateLiveResize, false, false, 9.4));
  assert(s.Update(kFrameStateLiveResize, false, false, 9.8));
}

void TestBattlePauseFlag() {
  std::vector<uint8_t> battle(0x11500);
  int players[2] = {};
  auto set_player = [&](size_t i, const void* p, uint8_t paused) {
    std::memcpy(battle.data() + 0x11058 + i * 0x20, &p, sizeof(p));
    battle[0x1104c + i * 0x20] = paused;
  };
  const uint32_t count = 2;
  std::memcpy(battle.data() + 0x11420, &count, sizeof(count));
  set_player(0, &players[0], 0);
  set_player(1, &players[1], 0);

  uint8_t previous = 9;
  battle[0x50] = 1;  // nobody paused, battle still marked paused
  assert(ReconcileBattlePauseFlag(battle.data(), &players[0], &previous));
  assert(battle[0x50] == 0 && previous == 1);
  assert(!ReconcileBattlePauseFlag(battle.data(), &players[0], &previous));

  set_player(1, &players[1], 1);
  assert(ReconcileBattlePauseFlag(battle.data(), &players[0], &previous));
  assert(battle[0x50] == 1 && previous == 0);

  battle[0x50] = 0;  // unknown player, bad count, null: hands off
  assert(!ReconcileBattlePauseFlag(battle.data(), &count, &previous));
  const uint32_t bad = 33;
  std::memcpy(battle.data() + 0x11420, &bad, sizeof(bad));
  assert(!ReconcileBattlePauseFlag(battle.data(), &players[0], &previous));
  assert(!ReconcileBattlePauseFlag(nullptr, &players[0], &previous));
  assert(battle[0x50] == 0);
}

void TestCardClassesAndWeapons() {
  const auto units = g::ParseUnits(
      "type Spears\ncategory infantry\nclass spearmen\n"
      "stat_pri 5, 2, no, 0, 0, melee, melee_simple, piercing, spear, 25, 1\n"
      "type Swords\ncategory infantry\nclass heavy\n"
      "stat_pri 13, 3, no, 0, 0, melee, melee_blade, slashing, sword, 25, 1\n"
      "type Axes\ncategory infantry\nclass heavy\n"
      "stat_pri 13, 3, no, 0, 0, melee, melee_blade, slashing, axe, 25, 1\n"
      "type Bows\ncategory infantry\nclass missile\n"
      "stat_pri 5, 1, bodkin_arrow, 120, 30, missile, missile_mechanical, piercing, none, 25, 1\n"
      "type Pavise\ncategory infantry\nclass missile\n"
      "stat_pri 12, 1, crossbow_BOLT, 120, 30, missile, missile_mechanical, piercing, none, 25, 1\n"
      "type Guard\ncategory cavalry\nclass heavy\nattributes general_unit, knight\n"
      "stat_pri 7, 6, no, 0, 0, melee, melee_simple, blunt, mace, 25, 1\n"
      "type Ram\ncategory siege\nclass heavy\n"
      "type Peasants\ncategory infantry\nclass light\n"
      "stat_pri 4, 1, no, 0, 0, melee, melee_simple, blunt, none, 25, 1\n");
  using C = g::CardClass;
  auto is = [&](const char* name, C cls, const char* group) {
    const auto& u = units.at(name);
    return u.card_class == cls && u.card_group == group;
  };
  assert(is("spears", C::MeleeInfantry, "spear"));
  assert(is("swords", C::MeleeInfantry, "sword"));
  assert(is("axes", C::MeleeInfantry, "axe"));
  assert(is("bows", C::RangedInfantry, "arrow"));
  assert(is("pavise", C::RangedInfantry, "bolt"));
  assert(is("guard", C::Cavalry, "mace"));
  assert(units.at("guard").role == g::Role::Skip);  // garrisons still leave bodyguards out
  assert(is("ram", C::Other, "heavy"));             // no weapon line: the unit's class
  assert(is("peasants", C::MeleeInfantry, "melee_simple"));
}

void TestGroupArmyCards() {
  using R = g::CardRank;
  using C = g::CardClass;
  static char ids[16];
  std::vector<g::ArmyCard> cards;
  std::string expected;
  auto add = [&](char id, R rank, C cls, const char* group, const char* name, float strength) {
    g::ArmyCard c;
    ids[cards.size()] = id;
    c.card = &ids[cards.size()];
    c.rank = rank;
    c.card_class = cls;
    c.group = group;
    c.name = name;
    c.strength = strength;
    cards.push_back(c);
  };
  add('k', R::Troops, C::Cavalry, "lance", "knights", 900);
  add('a', R::Troops, C::RangedInfantry, "arrow", "archers", 300);
  add('s', R::Troops, C::MeleeInfantry, "spear", "militia", 200);
  add('g', R::General, C::Other, "", "", 100);
  add('w', R::Troops, C::MeleeInfantry, "sword", "swordsmen", 500);
  add('S', R::Troops, C::MeleeInfantry, "spear", "sergeants", 600);
  add('H', R::FactionHeir, C::Other, "", "", 50);
  add('t', R::Troops, C::MeleeInfantry, "spear", "militia", 250);
  add('G', R::General, C::Other, "", "", 400);
  add('T', R::Troops, C::MeleeInfantry, "spear", "sergeants", 100);
  add('L', R::FactionLeader, C::Other, "", "", 10);
  add('c', R::Troops, C::Other, "heavy", "catapult", 9999);

  g::GroupArmyCards(&cards);
  std::string order;
  for (const auto& c : cards) order += *static_cast<const char*>(c.card);
  // Leader, heir, generals by strength; spears led by the strongest sergeant, each type together;
  // swords; archers; cavalry; siege.
  assert(order == "LHGg" "STts" "w" "a" "k" "c");

  const auto before = cards;
  g::GroupArmyCards(&cards);  // already in order: nothing moves
  for (size_t i = 0; i < cards.size(); ++i) assert(cards[i].card == before[i].card);

  std::vector<g::ArmyCard> empty;
  g::GroupArmyCards(&empty);
  g::GroupArmyCards(nullptr);
}

void TestEnvFlags() {
  ::unsetenv("MFMTW_M2EX_MODE");
  ::unsetenv("MFMTW_GROUP_ARMY_CARDS");
  ::unsetenv("MFMTW_RESHAPE_GROUPS");
  InitFromEnv();
  assert(!GetConfig().group_army_cards && !GetConfig().reshape_groups);
  ::setenv("MFMTW_GROUP_ARMY_CARDS", "1", 1);
  ::setenv("MFMTW_RESHAPE_GROUPS", "0", 1);
  InitFromEnv();  // extras: they work without M2EX Mode
  assert(GetConfig().group_army_cards && !GetConfig().reshape_groups);
  ::setenv("MFMTW_GROUP_ARMY_CARDS", "0", 1);
  ::setenv("MFMTW_RESHAPE_GROUPS", "1", 1);
  InitFromEnv();
  assert(!GetConfig().group_army_cards && GetConfig().reshape_groups);
}

}  // namespace

int main() {
  TestClientPixel();
  TestHover();
  TestCancelPendingPresses();
  TestPauseKeyRescue();
  TestWindowResizeGuard();
  TestStuckFrameStateGuard();
  TestBattlePauseFlag();
  TestCardClassesAndWeapons();
  TestGroupArmyCards();
  TestEnvFlags();
  std::cout << "input_window_test: all assertions passed\n";
  return 0;
}
