#include "src/ecs/World.h"
#include "src/game/ui/UiParts.h"
#include <cstdlib>
#include <iostream>

#define CHECK_TRUE(condition, message)                                         \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::cerr << "[FAIL] " << message << std::endl;                          \
      std::exit(1);                                                            \
    }                                                                          \
    std::cout << "[PASS] " << message << std::endl;                           \
  } while (0)

using game::components::UIBarGauge;
using game::components::UIImage;
using game::components::UIText;

int main() {
  // 既定構築した部品への操作は何もせず、落ちない。
  {
    game::ui::TextPart text;
    game::ui::ImagePart image;
    game::ui::BarGaugePart gauge;
    text.SetText(L"x");
    text.SetY(1.0f);
    text.SetBounds(1.0f, 2.0f, 3.0f, 4.0f);
    text.SetColor({1.0f, 0.0f, 0.0f, 1.0f});
    text.SetBackgroundColor({0.0f, 1.0f, 0.0f, 1.0f});
    text.SetVisible(false);
    text.SetOpacity(0.5f);
    image.SetTexture("a.png");
    image.SetVisible(false);
    image.SetOpacity(0.5f);
    gauge.SetVisible(false);
    gauge.SetOpacity(0.5f);
    bool called = false;
    text.Edit([&](UIText &) { called = true; });
    image.Edit([&](UIImage &) { called = true; });
    gauge.Edit([&](UIBarGauge &) { called = true; });
    CHECK_TRUE(!called, "既定構築した部品ではEditを呼ばない");
    CHECK_TRUE(!text.IsValid() && !image.IsValid() && !gauge.IsValid() &&
                   !text.Read() && !image.Read() && !gauge.Read(),
               "既定構築した部品は無効で、Readはnullptrを返す");

    game::ui::UiParts noWorld;
    CHECK_TRUE(!noWorld.AddText(UIText{}).IsValid() &&
                   !noWorld.AddImage(UIImage{}).IsValid() &&
                   !noWorld.AddBarGauge(UIBarGauge{}).IsValid(),
               "Worldを持たない入れ物は部品を作らない");
    noWorld.Remove(text);
    noWorld.SetVisible(true);
    noWorld.SetOpacity(0.5f);
    noWorld.DestroyAll();
    CHECK_TRUE(true, "Worldを持たない入れ物への操作で落ちない");
  }

  ecs::World world;
  game::ui::UiParts parts(world);

  UIText initialText;
  initialText.text = L"初期";
  initialText.x = 10.0f;
  UIText second;
  second.text = L"二つ目";
  game::ui::TextPart first = parts.AddText(initialText);
  game::ui::TextPart other = parts.AddText(second);
  game::ui::ImagePart image = parts.AddImage(UIImage::Create("a.png", 1.0f, 2.0f));
  UIBarGauge initialGauge;
  initialGauge.width = 123.0f;
  game::ui::BarGaugePart gauge = parts.AddBarGauge(initialGauge);
  CHECK_TRUE(world.GetEntityCount() == 4, "部品1つにつきエンティティを1つ作る");
  CHECK_TRUE(first.IsValid() && image.IsValid() && gauge.IsValid() &&
                 first.Read()->text == L"初期" && first.Read()->x == 10.0f &&
                 gauge.Read()->width == 123.0f,
             "渡した初期値で部品を作る");
  CHECK_TRUE(first == first && !(first == other),
             "部品は同じエンティティかどうかで比べられる");

  // 名前のある操作
  first.SetBounds(1.0f, 2.0f, 3.0f, 4.0f);
  first.SetColor({0.1f, 0.2f, 0.3f, 0.4f});
  first.SetBackgroundColor({0.5f, 0.6f, 0.7f, 0.8f});
  const UIText *text = first.Read();
  CHECK_TRUE(text->x == 1.0f && text->y == 2.0f && text->width == 3.0f &&
                 text->height == 4.0f && text->style.color.x == 0.1f &&
                 text->style.bgColor.w == 0.8f,
             "SetBounds / SetColor / SetBackgroundColor が値を書き換える");

  // Edit は無効でない部品に対して呼ばれ、書き換えが反映される。
  first.Edit([](UIText &ui) {
    ui.layer = 7;
    ui.style.borderWidth = 2.5f;
  });
  image.Edit([](UIImage &ui) { ui.rotation = 1.5f; });
  gauge.Edit([](UIBarGauge &ui) { ui.value = 0.25f; });
  CHECK_TRUE(first.Read()->layer == 7 && first.Read()->style.borderWidth == 2.5f &&
                 image.Read()->rotation == 1.5f && gauge.Read()->value == 0.25f,
             "Editで書き換えた内容がReadに反映される");

  // 入れ物の一括操作は、ゲージを含む全部品に効く。
  parts.SetVisible(false);
  parts.SetOpacity(0.5f);
  CHECK_TRUE(!first.Read()->visible && !other.Read()->visible &&
                 !image.Read()->visible && !gauge.Read()->isVisible &&
                 first.Read()->opacity == 0.5f && image.Read()->opacity == 0.5f &&
                 gauge.Read()->opacity == 0.5f,
             "入れ物のSetVisible / SetOpacity が文字・画像・ゲージすべてに効く");

  // Remove は渡した部品だけを消し、その部品を無効にする。
  parts.Remove(other);
  CHECK_TRUE(!other.IsValid() && world.GetEntityCount() == 3 && first.IsValid() &&
                 image.IsValid() && gauge.IsValid(),
             "Removeで部品1つだけを消し、渡した部品は無効になる");
  parts.Remove(other);
  CHECK_TRUE(world.GetEntityCount() == 3, "Removeを無効な部品に繰り返しても何も起きない");
  game::ui::TextPart copyOfFirst = first;
  parts.Remove(first);
  CHECK_TRUE(!first.IsValid() && !copyOfFirst.IsValid() && world.GetEntityCount() == 2,
             "消した部品のコピーも無効になる");
  copyOfFirst.SetText(L"消えた後");
  copyOfFirst.Edit([&](UIText &) { std::exit(1); });
  CHECK_TRUE(true, "消した部品のコピーへの操作で落ちない");

  game::ui::UiParts foreign(world);
  game::ui::TextPart foreignPart = foreign.AddText(UIText{});
  parts.Remove(foreignPart);
  CHECK_TRUE(foreignPart.IsValid() && world.GetEntityCount() == 3,
             "持っていない部品のRemoveは何もしない");
  foreign.DestroyAll();

  game::ui::ImagePart imageCopy = image;
  parts.Remove(image);
  game::ui::BarGaugePart gaugeCopy = gauge;
  parts.Remove(gauge);
  CHECK_TRUE(!image.IsValid() && !imageCopy.IsValid() && !gauge.IsValid() &&
                 !gaugeCopy.IsValid() && world.GetEntityCount() == 0,
             "画像とゲージもRemoveで消せる");

  // 破棄後の部品への操作は何もしない。入れ物は作り直せる。
  game::ui::TextPart afterAdd = parts.AddText(UIText{});
  game::ui::ImagePart afterImage = parts.AddImage(UIImage{});
  game::ui::BarGaugePart afterGauge = parts.AddBarGauge(UIBarGauge{});
  CHECK_TRUE(world.GetEntityCount() == 3, "Removeの後も部品を追加できる");
  parts.DestroyAll();
  CHECK_TRUE(world.GetEntityCount() == 0 && !afterAdd.IsValid() &&
                 !afterImage.IsValid() && !afterGauge.IsValid(),
             "DestroyAllで全部品のエンティティを破棄する");
  afterAdd.SetText(L"x");
  afterAdd.SetVisible(true);
  afterImage.SetTexture("b.png");
  afterGauge.SetVisible(true);
  parts.SetVisible(true);
  parts.SetOpacity(1.0f);
  parts.Remove(afterAdd);
  CHECK_TRUE(world.GetEntityCount() == 0, "破棄後の部品への操作でエンティティが増えない");

  game::ui::TextPart again = parts.AddText(UIText{});
  CHECK_TRUE(again.IsValid() && world.GetEntityCount() == 1,
             "DestroyAllの後も同じ入れ物で部品を作り直せる");
  parts.DestroyAll();

  // Remove した部品を入れ物は覚えていない。空いた番号を別の入れ物が使っても巻き込まない。
  for (int i = 0; i < 100; ++i) {
    game::ui::TextPart removed = parts.AddText(UIText{});
    parts.Remove(removed);
  }
  game::ui::UiParts neighbour(world);
  game::ui::TextPart neighbourPart = neighbour.AddText(UIText{});
  parts.DestroyAll();
  CHECK_TRUE(neighbourPart.IsValid() && world.GetEntityCount() == 1,
             "Removeを繰り返した入れ物のDestroyAllが、別の入れ物の部品を壊さない");
  neighbour.DestroyAll();

  std::cout << "All UiParts tests passed!\n";
  return 0;
}
