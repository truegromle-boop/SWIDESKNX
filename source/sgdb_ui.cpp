#include "app.h"
#include "icons.h"
#include "ui_draw.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

std::string sgdbKindLabel(int kind, bool ru) {
    if (kind == 1) return ru ? "Фоны (Hero)" : "Backgrounds (Hero)";
    return ru ? "Обложки (Grid)" : "Covers (Grid)";
}

} // namespace

void App::requestSteamGridDbKey() {
    bool canceled = true;
    const std::string value = platform_.openKeyboard(tr("SteamGridDB API key", "SteamGridDB API key"),
                                                     config_.steamGridDbKey, 128, canceled);
    if (canceled) return;
    std::string cleaned;
    for (unsigned char ch : value) {
        if (ch >= 33 && ch <= 126) cleaned.push_back(static_cast<char>(ch));
    }
    if (cleaned.size() > 128) cleaned.resize(128);
    config_.steamGridDbKey = cleaned;
    saveConfig();
    dirty_ = true;
    showToast(config_.steamGridDbKey.empty() ? tr("Ключ SteamGridDB удалён", "SteamGridDB key cleared")
                                            : tr("Ключ SteamGridDB сохранён", "SteamGridDB key saved"),
              1);
}

void App::openSteamGridPicker(const std::string &itemId) {
    LibraryItem *it = item(itemId);
    if (!it || it->type != ObjType::Game) {
        showToast(tr("SteamGridDB доступен для игр", "SteamGridDB is available for games"), 0);
        return;
    }
    sgdb_ = SgdbUiState{};
    sgdb_.active = true;
    sgdb_.itemId = itemId;
    sgdb_.title = displayTitle(*it);
    overlay_ = Overlay::SteamGrid;
    editMode_ = false;
    heldCard_ = -1;
    if (config_.steamGridDbKey.empty()) {
        sgdb_.stage = 5;
        sgdb_.error = tr("API-ключ SteamGridDB не задан. Укажите его: Настройки → Система → SteamGridDB API key.",
                         "SteamGridDB API key is not set. Add it in Settings → System → SteamGridDB API key.");
        dirty_ = true;
        return;
    }
    sgdb_.stage = 0;
    sgdb_.busy = true;
    sgdb_.busyText = tr("Поиск игры в SteamGridDB…", "Searching SteamGridDB…");
    const SgdbSnapshot stale = platform_.sgdbPoll();
    sgdb_.lastRevision = stale.revision;
    platform_.sgdbSearch(config_.steamGridDbKey, sgdb_.title);
    dirty_ = true;
}

void App::pollSteamGrid() {
    // Poll even when the picker is closed so a cancelled worker is joined and
    // its resources are released promptly (no lingering libnx thread handle).
    const SgdbSnapshot snap = platform_.sgdbPoll();
    if (!sgdb_.active) return;
    if (snap.revision == 0 || snap.revision == sgdb_.lastRevision) return;
    // Transient phases are published before the worker finishes; wait until a
    // terminal phase arrives so the final result with the same revision is not lost.
    if (snap.phase == SgdbPhase::Searching || snap.phase == SgdbPhase::LoadingAssets ||
        snap.phase == SgdbPhase::LoadingPreview || snap.phase == SgdbPhase::Applying) {
        return;
    }
    sgdb_.lastRevision = snap.revision;

    if (snap.phase == SgdbPhase::Error) {
        if (snap.request == 3 && sgdb_.stage == 2) {
            sgdb_.busy = false;
            sgdb_.stage = 2;
            sgdb_.error = snap.error.empty() ? tr("Не удалось загрузить превью", "Could not load preview") : snap.error;
        } else if (snap.request == 2 && !sgdb_.matches.empty()) {
            // Keep the match list so the user can retry just the artwork fetch
            // (A on the selected game) instead of repeating the whole search.
            sgdb_.busy = false;
            sgdb_.stage = 1;
            sgdb_.error = snap.error.empty() ? tr("Не удалось загрузить варианты", "Could not load artwork") : snap.error;
        } else {
            sgdb_.busy = false;
            sgdb_.stage = 5;
            sgdb_.error = snap.error.empty() ? tr("Ошибка SteamGridDB", "SteamGridDB error") : snap.error;
        }
        dirty_ = true;
        return;
    }

    if (snap.request == 1 && snap.phase == SgdbPhase::MatchesReady) {
        sgdb_.matches = snap.matches;
        sgdb_.busy = false;
        sgdb_.error.clear();
        if (sgdb_.matches.empty()) {
            sgdb_.stage = 5;
            sgdb_.error = tr("Игра не найдена в SteamGridDB", "Game not found in SteamGridDB");
        } else {
            sgdb_.stage = 1;
            sgdb_.matchIndex = 0;
        }
        dirty_ = true;
    } else if (snap.request == 2 && snap.phase == SgdbPhase::AssetsReady) {
        sgdb_.assets = snap.assets;
        sgdb_.busy = false;
        sgdb_.stage = 2;
        sgdb_.assetIndex = 0;
        sgdb_.preview = Image{};
        sgdb_.previewToken = -1;
        sgdb_.error.clear();
        if (!sgdb_.assets.empty()) {
            sgdbSelectAsset(0);
        } else {
            sgdb_.info = tr("Вариантов нет — переключите тип (X) или выберите другое совпадение (B)",
                            "No artwork — switch the kind (X) or pick another match (B)");
        }
        dirty_ = true;
    } else if (snap.request == 3 && snap.phase == SgdbPhase::PreviewReady) {
        if (snap.previewToken != sgdb_.previewToken) {
            Image img;
            if (platform_.loadImageFile(snap.previewPath, img) && img.valid()) {
                sgdb_.preview = std::move(img);
            } else {
                sgdb_.preview = Image{};
            }
            sgdb_.previewToken = snap.previewToken;
        }
        sgdb_.busy = false;
        sgdb_.stage = 2;
        sgdb_.error.clear();
        dirty_ = true;
    } else if (snap.request == 4 && snap.phase == SgdbPhase::Applied) {
        invalidatePageHistory();
        LibraryItem *it = item(sgdb_.itemId);
        if (it) {
            it->iconState = 0;
            it->icon = Image{};
        }
        config_.items[sgdb_.itemId].cover = "auto";
        saveConfig();
        showToast(tr("Обложка SteamGridDB установлена", "SteamGridDB cover applied"), 1);
        overlay_ = Overlay::None;
        sgdb_.active = false;
        dirty_ = true;
    }
}

void App::sgdbStartAssets(int index) {
    if (sgdb_.busy) return;
    if (index < 0 || index >= static_cast<int>(sgdb_.matches.size())) return;
    sgdb_.matchIndex = index;
    sgdb_.assets.clear();
    sgdb_.preview = Image{};
    sgdb_.previewToken = -1;
    sgdb_.assetIndex = 0;
    sgdb_.error.clear();
    sgdb_.stage = 0;
    sgdb_.busy = true;
    sgdb_.busyText = tr("Загрузка вариантов…", "Loading artwork…");
    platform_.sgdbLoadAssets(config_.steamGridDbKey, sgdb_.matches[static_cast<size_t>(index)].id, sgdb_.kind);
    dirty_ = true;
}

void App::sgdbSelectAsset(int index) {
    if (sgdb_.busy || sgdb_.assets.empty()) return;
    const int n = static_cast<int>(sgdb_.assets.size());
    if (index < 0) index = n - 1;
    if (index >= n) index = 0;
    sgdb_.assetIndex = index;
    sgdb_.preview = Image{};
    sgdb_.previewToken = -1;
    sgdb_.error.clear();
    const SgdbAsset &a = sgdb_.assets[static_cast<size_t>(index)];
    std::string info = std::to_string(index + 1) + " / " + std::to_string(n);
    if (a.width > 0 && a.height > 0) info += " · " + std::to_string(a.width) + "×" + std::to_string(a.height);
    if (a.score > 0) info += " · score " + std::to_string(a.score);
    sgdb_.info = info;
    sgdb_.busy = true;
    sgdb_.busyText = tr("Загрузка превью…", "Loading preview…");
    platform_.sgdbLoadPreview(index);
    dirty_ = true;
}

void App::sgdbToggleKind() {
    if (sgdb_.busy) return;
    if (sgdb_.stage == 1) {
        sgdb_.kind = sgdb_.kind == 0 ? 1 : 0;
        dirty_ = true;
    } else if (sgdb_.stage == 2) {
        sgdb_.kind = sgdb_.kind == 0 ? 1 : 0;
        const int mi = sgdb_.matchIndex;
        sgdb_.busy = false;
        sgdbStartAssets(mi);
    }
}

void App::sgdbClearCover() {
    if (sgdb_.busy) return;
    invalidatePageHistory();
    platform_.sgdbClearCover(sgdb_.itemId);
    LibraryItem *it = item(sgdb_.itemId);
    if (it) {
        it->iconState = 0;
        it->icon = Image{};
    }
    overlay_ = Overlay::None;
    sgdb_.active = false;
    showToast(tr("Обложка сброшена", "Cover reset"), 0);
    dirty_ = true;
}

void App::navigateSteamGrid(uint32_t p) {
    if (p & Btn::Back) {
        if (sgdb_.busy) {
            // Closing while a request is in flight cancels the worker; the next
            // poll reaps it without blocking the UI.
            platform_.sgdbCancel();
            overlay_ = Overlay::None;
            sgdb_.active = false;
            sgdb_.busy = false;
            dirty_ = true;
            return;
        }
        if (sgdb_.stage == 2) {
            sgdb_.stage = 1;
            sgdb_.error.clear();
            dirty_ = true;
            return;
        }
        overlay_ = Overlay::None;
        sgdb_.active = false;
        dirty_ = true;
        return;
    }
    if (sgdb_.busy) return;
    if (sgdb_.stage == 5) {
        if (p & Btn::Confirm) {
            if (!config_.steamGridDbKey.empty() && !sgdb_.itemId.empty()) {
                openSteamGridPicker(sgdb_.itemId);
            } else {
                overlay_ = Overlay::None;
                sgdb_.active = false;
                dirty_ = true;
            }
        } else if (p & Btn::Context) {
            overlay_ = Overlay::None;
            sgdb_.active = false;
            dirty_ = true;
        }
        return;
    }
    if (sgdb_.stage == 1) {
        if (p & Btn::Context) {
            sgdbToggleKind();
            return;
        }
        if (p & Btn::Confirm) {
            sgdbStartAssets(sgdb_.matchIndex);
            return;
        }
        int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
        if (dy && !sgdb_.matches.empty()) {
            const int n = static_cast<int>(sgdb_.matches.size());
            sgdb_.matchIndex = ((sgdb_.matchIndex + dy) % n + n) % n;
            dirty_ = true;
        }
        return;
    }
    if (sgdb_.stage == 2) {
        if (p & Btn::Context) {
            sgdbToggleKind();
            return;
        }
        if (p & Btn::Favorite) {
            sgdbClearCover();
            return;
        }
        if (p & Btn::Confirm) {
            if (sgdb_.assets.empty()) return;
            sgdb_.stage = 0;
            sgdb_.busy = true;
            sgdb_.busyText = tr("Скачивание обложки…", "Downloading cover…");
            platform_.sgdbApply(sgdb_.itemId, sgdb_.assetIndex);
            dirty_ = true;
            return;
        }
        int dx = (p & Btn::Right || p & Btn::Next ? 1 : 0) - (p & Btn::Left || p & Btn::Prev ? 1 : 0);
        if (dx) sgdbSelectAsset(sgdb_.assetIndex + dx);
        return;
    }
}

void App::drawSteamGridOverlay(Canvas &c) {
    RGBA sgdbScrim = rgba255(4, 7, 16, 178);
    if (pal_.chrome == ThemeChrome::Win98) sgdbScrim = rgba255(0, 0, 0, 118);
    else if (pal_.chrome == ThemeChrome::Socoma) sgdbScrim = rgba255(0, 0, 0, 152);
    c.fillRect(0.0f, 0.0f, kW, kH, sgdbScrim);
    const float px = 130.0f, py = 54.0f, pw = 1020.0f, ph = 612.0f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    addHit("sgdb:none", px, py, pw, ph);

    TextStyle titleTs{FontWeight::SemiBold, 21.0f, pal_.text};
    textVL(c, px + 30.0f, py + 18.0f, 32.0f, titleTs, tr("Обложка SteamGridDB", "SteamGridDB cover"));
    TextStyle subTs{FontWeight::Regular, 13.0f, pal_.textDim};
    textVR(c, px + pw - 64.0f, py + 18.0f, 32.0f, subTs,
           text_.ellipsize(pw - 380.0f, subTs, sgdb_.title));
    // Always-available close control (touch).
    c.fillCircle(px + pw - 30.0f, py + 34.0f, 14.0f, alphaOf(pal_.text, pal_.dark ? 22 : 16));
    c.strokeCircle(px + pw - 30.0f, py + 34.0f, 14.0f, 1.0f, pal_.stroke);
    drawIcon(c, Icon::Close, px + pw - 30.0f, py + 34.0f, 12.0f, pal_.textDim);
    addHit("sgdb:close", px + pw - 48.0f, py + 14.0f, 40.0f, 40.0f);
    c.fillRect(px + 26.0f, py + 58.0f, pw - 52.0f, 1.0f, pal_.stroke);

    const float cx = px + pw * 0.5f;
    const float contentY = py + 78.0f;

    if (sgdb_.stage == 0) {
        drawSpinner(c, cx, contentY + 190.0f, 30.0f, 6.0f, animTime_ * 5.0f, pal_.accent);
        TextStyle ts{FontWeight::Medium, 17.0f, pal_.text};
        textVC(c, cx, contentY + 238.0f, 28.0f, ts, sgdb_.busyText);
        TextStyle hs{FontWeight::Regular, 13.0f, pal_.textDim};
        textVC(c, cx, contentY + 276.0f, 24.0f, hs, tr("Подождите, идёт обмен с SteamGridDB", "Please wait, talking to SteamGridDB"));
        return;
    }

    if (sgdb_.stage == 5) {
        c.fillCircle(cx, contentY + 130.0f, 34.0f, alphaOf(pal_.warning, 34));
        drawIcon(c, Icon::Warning, cx, contentY + 130.0f, 34.0f, pal_.warning);
        TextStyle ts{FontWeight::SemiBold, 18.0f, pal_.text};
        textVC(c, cx, contentY + 186.0f, 28.0f, ts, tr("Не удалось получить обложку", "Could not get the cover"));
        TextStyle es{FontWeight::Regular, 14.0f, pal_.textDim};
        auto lines = text_.wrap(pw - 220.0f, es, sgdb_.error, 4);
        float ly = contentY + 228.0f;
        for (const auto &l : lines) {
            textVC(c, cx, ly, 24.0f, es, l);
            ly += 24.0f;
        }
        if (!config_.steamGridDbKey.empty()) {
            const float totalW = keyHintWidth("A", tr("Повторить", "Retry")) + 18.0f +
                                 keyHintWidth("B", tr("Закрыть", "Close"));
            float hx = cx - totalW * 0.5f;
            drawKeyHint(c, hx, py + ph - 54.0f, "A", tr("Повторить", "Retry"));
            hx += keyHintWidth("A", tr("Повторить", "Retry")) + 18.0f;
            drawKeyHint(c, hx, py + ph - 54.0f, "B", tr("Закрыть", "Close"));
            addHit("sgdb:retry", cx - 160.0f, py + ph - 68.0f, 320.0f, 48.0f);
        } else {
            drawKeyHint(c, cx - keyHintWidth("B", tr("Закрыть", "Close")) * 0.5f, py + ph - 54.0f, "B",
                        tr("Закрыть", "Close"));
        }
        return;
    }

    if (sgdb_.stage == 1) {
        TextStyle info{FontWeight::Medium, 14.0f, pal_.textDim};
        textVL(c, px + 32.0f, contentY, 22.0f, info,
               tr("Выберите игру · тип: ", "Choose the game · kind: ") + sgdbKindLabel(sgdb_.kind, ru()));
        const float listY = contentY + 34.0f;
        const int n = static_cast<int>(sgdb_.matches.size());
        const int visible = 7;
        int first = std::clamp(sgdb_.matchIndex - visible / 2, 0, std::max(0, n - visible));
        for (int row = 0; row < visible && first + row < n; ++row) {
            const int i = first + row;
            const float ry = listY + static_cast<float>(row) * 58.0f;
            const bool sel = (i == sgdb_.matchIndex);
            const bool w98 = pal_.chrome == ThemeChrome::Win98;
            const bool soc = pal_.chrome == ThemeChrome::Socoma;
            const bool lightSel = sel && !pal_.dark && !w98 && !soc;
            RGBA rowFill;
            if (sel) rowFill = w98 ? rgb(0, 0, 128) : (soc ? rgba255(58, 58, 60, 255)
                                                         : (lightSel ? pal_.accent : rgba255(48, 58, 100, 210)));
            else rowFill = w98 ? rgb(223, 223, 223) : (soc ? rgba255(44, 44, 46, 235) : rgba255(255, 255, 255, 18));
            c.fillRoundRect(px + 32.0f, ry, pw - 64.0f, 50.0f, 14.0f, rowFill);
            if (sel) c.strokeRoundRect(px + 32.5f, ry + 0.5f, pw - 65.0f, 49.0f, 13.5f, 1.6f, pal_.accent);
            const bool selLightText = (sel && w98) || lightSel;
            TextStyle nameTs{FontWeight::SemiBold, 16.0f, selLightText ? rgb(255, 255, 255) : pal_.text};
            textVL(c, px + 52.0f, ry, 50.0f, nameTs, text_.ellipsize(pw - 260.0f, nameTs, sgdb_.matches[static_cast<size_t>(i)].name));
            TextStyle scoreTs{FontWeight::Regular, 13.0f, selLightText ? rgba255(236, 243, 255, 224) : pal_.textDim};
            int pct = static_cast<int>(std::lround(sgdb_.matches[static_cast<size_t>(i)].matchScore * 100.0f));
            textVR(c, px + pw - 52.0f, ry, 50.0f, scoreTs, std::to_string(pct) + "%");
            addHit("sgdb:match:" + std::to_string(i), px + 32.0f, ry, pw - 64.0f, 50.0f);
        }
        if (!sgdb_.error.empty()) {
            TextStyle ets{FontWeight::Medium, 12.5f, pal_.warning};
            textVL(c, px + 32.0f, py + ph - 84.0f, 22.0f, ets,
                   text_.ellipsize(pw - 64.0f, ets, sgdb_.error));
        }
        float hx = px + 32.0f, hy = py + ph - 54.0f;
        const char *aLabel = sgdb_.error.empty() ? tr("Выбрать", "Select") : tr("Повторить", "Retry");
        drawKeyHint(c, hx, hy, "A", aLabel);
        hx += keyHintWidth("A", aLabel) + 18.0f;
        drawKeyHint(c, hx, hy, "X", tr("Тип", "Kind"));
        hx += keyHintWidth("X", tr("Тип", "Kind")) + 18.0f;
        drawKeyHint(c, hx, hy, "B", tr("Назад", "Back"));
        return;
    }

    // Stage 2: asset browser with preview.
    const bool hasAssets = !sgdb_.assets.empty();
    TextStyle info{FontWeight::Medium, 13.5f, pal_.textDim};
    std::string head = tr("Вариант: ", "Artwork: ") + (hasAssets ? sgdb_.info : std::string("—"));
    textVL(c, px + 32.0f, contentY, 22.0f, info, head);
    textVR(c, px + pw - 32.0f, contentY, 22.0f, info, tr("Тип: ", "Kind: ") + sgdbKindLabel(sgdb_.kind, ru()));

    const float prevX = px + 32.0f, prevY = contentY + 32.0f;
    const float prevW = 470.0f, prevH = 330.0f;
    RGBA prevFill = rgba255(8, 11, 22, 170);
    RGBA prevStroke = rgba255(255, 255, 255, 38);
    if (pal_.chrome == ThemeChrome::Win98) { prevFill = rgb(0, 0, 0); prevStroke = rgb(128, 128, 128); }
    else if (pal_.chrome == ThemeChrome::Socoma) { prevFill = rgb(28, 28, 30); prevStroke = pal_.stroke; }
    c.fillRoundRect(prevX, prevY, prevW, prevH, 18.0f, prevFill);
    c.strokeRoundRect(prevX + 0.5f, prevY + 0.5f, prevW - 1.0f, prevH - 1.0f, 17.5f, 1.0f, prevStroke);
    if (sgdb_.preview.valid()) {
        const float scale = std::min((prevW - 24.0f) / static_cast<float>(sgdb_.preview.w),
                                     (prevH - 24.0f) / static_cast<float>(sgdb_.preview.h));
        const float dw = static_cast<float>(sgdb_.preview.w) * scale;
        const float dh = static_cast<float>(sgdb_.preview.h) * scale;
        c.drawImageScaled(sgdb_.preview, prevX + (prevW - dw) * 0.5f, prevY + (prevH - dh) * 0.5f, dw, dh, 1.0f);
    } else {
        drawSpinner(c, prevX + prevW * 0.5f, prevY + prevH * 0.5f, 24.0f, 5.0f, animTime_ * 5.0f, pal_.accent);
        TextStyle lts{FontWeight::Regular, 13.0f, pal_.textDim};
        textVC(c, prevX + prevW * 0.5f, prevY + prevH * 0.5f + 38.0f, 22.0f, lts,
               hasAssets ? tr("Загрузка превью…", "Loading preview…") : tr("Нет вариантов", "No artwork"));
    }
    if (hasAssets) {
        addHit("sgdb:prev", prevX + 10.0f, prevY + prevH * 0.5f - 30.0f, 44.0f, 60.0f);
        addHit("sgdb:next", prevX + prevW - 54.0f, prevY + prevH * 0.5f - 30.0f, 44.0f, 60.0f);
        if (!sgdb_.busy) {
            drawIcon(c, Icon::ChevronLeft, prevX + 28.0f, prevY + prevH * 0.5f, 24.0f, pal_.text);
            drawIcon(c, Icon::ChevronRight, prevX + prevW - 28.0f, prevY + prevH * 0.5f, 24.0f, pal_.text);
        }
    }

    const float sideX = prevX + prevW + 28.0f;
    const float sideW = px + pw - 32.0f - sideX;
    TextStyle matchTs{FontWeight::SemiBold, 17.0f, pal_.text};
    if (!sgdb_.matches.empty() && sgdb_.matchIndex < static_cast<int>(sgdb_.matches.size())) {
        textVL(c, sideX, prevY + 4.0f, 26.0f, matchTs,
               text_.ellipsize(sideW, matchTs, sgdb_.matches[static_cast<size_t>(sgdb_.matchIndex)].name));
    }
    TextStyle body{FontWeight::Regular, 13.5f, pal_.textDim};
    textVL(c, sideX, prevY + 42.0f, 22.0f, body, tr("Стрелки — листать варианты", "Arrows — browse artwork"));
    textVL(c, sideX, prevY + 70.0f, 22.0f, body, tr("A — установить обложку", "A — apply cover"));
    textVL(c, sideX, prevY + 98.0f, 22.0f, body, tr("X — обложки / фоны", "X — covers / backgrounds"));
    textVL(c, sideX, prevY + 126.0f, 22.0f, body, tr("Y — сбросить обложку", "Y — reset cover"));
    textVL(c, sideX, prevY + 154.0f, 22.0f, body, tr("B — к списку игр", "B — back to matches"));
    if (!sgdb_.error.empty()) {
        TextStyle ets{FontWeight::Medium, 13.0f, pal_.warning};
        auto lines = text_.wrap(sideW, ets, sgdb_.error, 3);
        float ey = prevY + 194.0f;
        for (const auto &l : lines) {
            textVL(c, sideX, ey, 20.0f, ets, l);
            ey += 20.0f;
        }
    }
    if (hasAssets) {
        addHit("sgdb:apply", sideX, prevY + 62.0f, sideW, 32.0f);
        addHit("sgdb:kind", sideX, prevY + 90.0f, sideW, 32.0f);
        addHit("sgdb:clear", sideX, prevY + 118.0f, sideW, 32.0f);
    }
    addHit("sgdb:back", sideX, prevY + 146.0f, sideW, 32.0f);

    const float hintY = py + ph - 54.0f;
    float hx = px + 32.0f;
    if (hasAssets) {
        drawKeyHint(c, hx, hintY, "A", tr("Установить", "Apply"));
        hx += keyHintWidth("A", tr("Установить", "Apply")) + 16.0f;
    }
    drawKeyHint(c, hx, hintY, "X", hasAssets ? tr("Тип", "Kind") : tr("Тип матча", "Kind"));
    hx += keyHintWidth("X", tr("Тип", "Kind")) + 16.0f;
    if (hasAssets) {
        drawKeyHint(c, hx, hintY, "Y", tr("Сбросить", "Reset"));
        hx += keyHintWidth("Y", tr("Сбросить", "Reset")) + 16.0f;
    }
    drawKeyHint(c, hx, hintY, "B", tr("Назад", "Back"));
}
