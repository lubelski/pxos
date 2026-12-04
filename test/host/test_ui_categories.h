// Categories' host tests in Memos and Tasks (src/ui/app_categories.cpp,
// store/categories.h), a part of test_ui.cpp kept in a file of its own:
// included there after test_ui_tasks.h, whose helpers it uses (TaskRig,
// seedTasks, popupItemAt). Placeholder records only, from the design's
// illustration data (page "Categories").
#pragma once

namespace {

const char* const kPickerAll[] = {"All", "Personal", "Work", "Unfiled", "Edit Categories…"};
const char* const kPickerOwn[] = {"Personal", "Work", "Unfiled", "Edit Categories…"};

// The title row's picker showing `value`, upright: its middle, and where
// its list opens from.
Point pickerAt(const char* value) { return {480 - 15 - Surface::textWidth(fonts::kBold, value) / 2, 28}; }
int pickerTextX(const char* value) { return 480 - 15 - Surface::textWidth(fonts::kBold, value); }

// Item `item` of the title picker's list, upright, `n` items, `sel` chosen.
Point pickerItem(const char* value, const char* const* items, int n, int sel, int item) {
  return popupItemAt(pickerTextX(value), 11, items, n, sel, {480, 720}, item);
}

// Edit Categories upright with the keyboard closed: seven lines of 50 px
// in a box from y 266, the dialog from 194; OK, New, Rename and Delete…
// 72 px above its foot at 712.
constexpr int kEditTop = 712 - (168 + 7 * 50);
constexpr Point editLine(int k) { return {200, kEditTop + 72 + 4 + 50 * k + 25}; }
constexpr Point kEditOk = {24 + 51, 712 - 72 + 28}, kEditNew = {24 + 110 + 51, 712 - 72 + 28},
                kEditRename = {24 + 220 + 51, 712 - 72 + 28}, kEditDelete = {24 + 330 + 51, 712 - 72 + 28};
// The name dialog, above the keyboard (its rule at 456): 232 px tall from
// y 216; OK and Cancel 72 px above its foot.
constexpr Point kNameOk = {86, 448 - 72 + 28}, kNameCancel = {234, 448 - 72 + 28};
// A question or an alert, 296 px tall: over Edit Categories it ends at
// 712; over the name dialog, above the keyboard.
constexpr Point kAskAction = {94, 712 - 72 + 28}, kAskCancel = {250, 712 - 72 + 28};
constexpr Point kAskOkAboveKeys = {94, 448 - 72 + 28};
// Memo Details, 264 px tall from y 448: the Category row at 544, and OK,
// Cancel and Delete… 80 px above its foot.
constexpr Point kMemoDetailsCategory = {240, 448 + 96 + 14};
constexpr Point kMemoDetailsOk = {86, 712 - 80 + 28}, kMemoDetailsCancel = {234, 712 - 80 + 28},
                kMemoDetailsDelete = {388, 712 - 80 + 28};

// What is drawn over the screen, whatever its page.
bool over(const Rig& r, const char* overlay) {
  return r.where().find(std::string("overlay=") + overlay) != std::string::npos;
}
bool kbShown(const Rig& r) { return r.where().find(" kb=") != std::string::npos; }

// The memo's stored category, by id.
uint32_t memoCategory(TestStore& st, uint32_t id) {
  const int i = st.memos.indexOf(id);
  CHECK(i >= 0);
  return i >= 0 ? store::categoryOf(st.memos.at(i).fields) : 0xFFFFFFFFu;
}
uint32_t catNumber(App& app, int list, const char* name) {
  const store::Category* c = app.categories().list(list).findName(name);
  return c ? c->number : 0;
}

}  // namespace

// --- The picker and the list ---------------------------------------------------------

void test_categories_memos_picker() {
  TestStore st;
  MemoRig r(&st);
  r.openMemos();
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  // Memos from before categories, and the placeholders: Unfiled.
  for (int i = 0; i < st.memos.count(); ++i) CHECK(store::categoryOf(st.memos.at(i).fields) == store::kUnfiled);
  // The picker: All, the categories A to Z, Unfiled, then Edit Categories…
  // under a rule (design row 1a).
  const Point p = pickerAt("All");
  CHECK(r.tap(p.x, p.y) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1 overlay=popup") && logged("ui: popup open kind=list_category"));
  renderBoth(r.app, r.t, "categories-memos-picker");
  // Work: none of them; the list says nothing (decided: as Palm's).
  const Point work = pickerItem("All", kPickerAll, 5, 0, 2);
  CHECK(r.tap(work.x, work.y) != Refresh::None);
  CHECK(logged("ui: category show app=memos category=\"Work\""));
  CHECK(r.at("screen=memos page=1/1 overlay=none category=\"Work\""));
  renderBoth(r.app, r.t, "categories-memos-empty");
  // New under Work: the memo takes it.
  r.tap(80, 676);
  CHECK(r.at("screen=memo:1/1"));
  r.showEach = false;
  r.type("meeting notes");
  r.tap(80, 426);  // Done, above the keys
  CHECK(logged("ui: memo saved id=0000000a index=1 "));
  const uint32_t work10 = catNumber(r.app, kCatMemos, "Work");
  CHECK(memoCategory(st, 10) == work10);
  CHECK(r.at("screen=memos page=1/1 overlay=none category=\"Work\""));
  renderBoth(r.app, r.t, "categories-memos-filtered");
  // All again: ten memos, numbered from 1, the new one last.
  r.tap(pickerAt("Work").x, 28);
  const Point all = pickerItem("Work", kPickerAll, 5, 2, 0);
  r.tap(all.x, all.y);
  // Ten memos: two pages at Classic's line, one at Compact's.
  CHECK(r.at(lay().line < kClassicLine ? "screen=memos page=1/1 overlay=none" : "screen=memos page=1/2 overlay=none") &&
        r.where().find("category=") == std::string::npos);
  // Unfiled: the nine.
  r.tap(pickerAt("All").x, 28);
  const Point unfiled = pickerItem("All", kPickerAll, 5, 0, 3);
  r.tap(unfiled.x, unfiled.y);
  CHECK(r.at("screen=memos page=1/1 overlay=none category=\"Unfiled\""));
  // New under All is Unfiled, as on Palm.
  r.tap(pickerAt("Unfiled").x, 28);
  const Point all2 = pickerItem("Unfiled", kPickerAll, 5, 3, 0);
  r.tap(all2.x, all2.y);
  r.tap(kBarKeyboard, kBarY);  // keyboard open: a letter starts a memo
  r.type("x");
  CHECK(r.at("screen=memo:11/11"));
  r.tap(80, 426);
  CHECK(memoCategory(st, 11) == store::kUnfiled);
  // The card file names it; the store holds its number.
  CHECK(std::string(st.memos.cardTextOf(st.memos.at(st.memos.indexOf(10)))).find("\ncategory: Work\n") !=
        std::string::npos);
  CHECK(fieldsText(st.memos.at(st.memos.indexOf(10)).fields) ==
        "category-number: " + std::to_string(work10) + "\n");
}

void test_categories_edit() {
  TestStore st;
  MemoRig r(&st);
  r.openMemos();
  // Two memos in Work.
  {
    bool stored;
    MemoBook b(&st.memos);
    const uint32_t w = catNumber(r.app, kCatMemos, "Work");
    b.setCategory(1, w, stored);
    b.setCategory(2, w, stored);
  }
  r.tap(pickerAt("All").x, 28);
  const Point edit = pickerItem("All", kPickerAll, 5, 0, 4);
  CHECK(r.tap(edit.x, edit.y) != Refresh::None);
  CHECK(over(r, "edit_categories"));
  CHECK(logged("ui: dialog open name=edit_categories app=memos count=2"));
  renderBoth(r.app, r.t, "categories-edit");

  // New: the name dialog with the keyboard open below it.
  CHECK(r.tap(kEditNew.x, kEditNew.y) == Refresh::Fast);
  CHECK(over(r, "name_category") && r.where().find("kb=letters-shift") != std::string::npos);
  // OK with nothing, or only spaces, does nothing.
  CHECK(r.tap(kNameOk.x, kNameOk.y) == Refresh::None);
  r.showEach = false;
  r.press(kSpace);
  r.press(kSpace);
  CHECK(r.tap(kNameOk.x, kNameOk.y) == Refresh::None);
  CHECK(logged("ui: dialog ok name=name_category result=empty"));
  r.press(kDel);
  r.press(kDel);
  r.type("travel");  // a capital first: New starts with shift on
  renderBoth(r.app, r.t, "categories-name-new");
  // A name holds 15 characters at most.
  r.type("ling and more");
  CHECK(logged("ui: kb full name_chars=15"));
  for (int i = 0; i < 9; ++i) r.press(kDel);
  CHECK(r.tap(kNameOk.x, kNameOk.y) == Refresh::Fast);
  CHECK(logged("ui: category new app=memos number=3 name=\"Travel\" stored=1"));
  // Back to Edit Categories, the keyboard closed again, Travel chosen.
  CHECK(over(r, "edit_categories") && !kbShown(r));
  const store::CategoryList& l = r.app.categories().list(kCatMemos);
  CHECK(l.count() == 3 && l.at(1).name == "Travel");

  // New with a name that exists, in another case: an alert, back to the
  // name to change it.
  r.tap(kEditNew.x, kEditNew.y);
  r.type("work");
  CHECK(r.tap(kNameOk.x, kNameOk.y) == Refresh::Fast);
  CHECK(over(r, "category_question"));
  CHECK(logged("ui: alert open name=category_taken"));
  renderBoth(r.app, r.t, "categories-name-taken");
  CHECK(r.tap(kAskOkAboveKeys.x, kAskOkAboveKeys.y) == Refresh::Fast);
  CHECK(over(r, "name_category") && kbShown(r));
  // And a built-in name.
  for (int i = 0; i < 4; ++i) r.press(kDel);
  r.press(kShift);
  r.type("unfiled");
  r.tap(kNameOk.x, kNameOk.y);
  CHECK(over(r, "category_question"));
  r.tap(kAskOkAboveKeys.x, kAskOkAboveKeys.y);
  CHECK(r.tap(kNameCancel.x, kNameCancel.y) == Refresh::Fast);
  CHECK(over(r, "edit_categories") && l.count() == 3);

  // Rename: Travel (the line chosen) to Trips. The records are not
  // touched; their card files are written again.
  CHECK(r.tap(editLine(1).x, editLine(1).y) == Refresh::None);  // already chosen
  CHECK(r.tap(kEditRename.x, kEditRename.y) == Refresh::Fast);
  CHECK(over(r, "name_category"));
  renderBoth(r.app, r.t, "categories-name-rename");
  for (int i = 0; i < 4; ++i) r.press(kDel);
  r.type("ips");
  {
    bool stored;
    MemoBook b(&st.memos);
    b.setCategory(3, 3, stored);  // a memo in Travel
  }
  const uint32_t revBefore = st.memos.at(st.memos.indexOf(3)).rev;
  r.tap(kNameOk.x, kNameOk.y);
  CHECK(logged("ui: category renamed app=memos number=3 name=\"Trips\" stored=1"));
  CHECK(l.findName("Trips") && !l.findName("Travel"));
  CHECK(st.memos.at(st.memos.indexOf(3)).rev == revBefore && st.memos.at(st.memos.indexOf(3)).cardPending);
  CHECK(std::string(st.memos.cardTextOf(st.memos.at(st.memos.indexOf(3)))).find("\ncategory: Trips\n") !=
        std::string::npos);

  // Rename onto a name that exists: asked, then merged (row 2b).
  r.tap(kEditRename.x, kEditRename.y);
  for (int i = 0; i < 5; ++i) r.press(kDel);
  r.press(kShift);
  r.type("personal");
  r.tap(kNameOk.x, kNameOk.y);
  CHECK(over(r, "category_question"));
  CHECK(logged("ui: alert open name=category_merge from=3 to=1"));
  renderBoth(r.app, r.t, "categories-merge");
  // Cancel: nothing changed.
  r.tap(kAskCancel.x, kAskCancel.y);
  CHECK(over(r, "edit_categories") && l.findName("Trips"));
  r.tap(kEditRename.x, kEditRename.y);
  for (int i = 0; i < 5; ++i) r.press(kDel);
  r.press(kShift);
  r.type("personal");
  r.tap(kNameOk.x, kNameOk.y);
  CHECK(r.tap(kAskAction.x, kAskAction.y) == Refresh::Fast);
  CHECK(logged("ui: category moved app=memos from=3 to=1 records=1 stored=1"));
  CHECK(!l.findName("Trips") && memoCategory(st, 3) == 1);

  // Delete…: asks with the count, then the memos go to Unfiled.
  CHECK(r.tap(editLine(1).x, editLine(1).y) == Refresh::Fast);  // Work
  CHECK(r.tap(kEditDelete.x, kEditDelete.y) == Refresh::Fast);
  CHECK(over(r, "category_question"));
  renderBoth(r.app, r.t, "categories-delete");
  CHECK(r.tap(kAskAction.x, kAskAction.y) == Refresh::Fast);
  CHECK(logged("ui: category moved app=memos from=2 to=0 records=2 stored=1"));
  CHECK(memoCategory(st, 1) == store::kUnfiled && memoCategory(st, 2) == store::kUnfiled && l.count() == 1);
  // A category with none asks too, saying so.
  r.tap(kEditDelete.x, kEditDelete.y);
  CHECK(over(r, "category_question"));
  r.tap(kAskCancel.x, kAskCancel.y);

  // The limit: New at 15 says why; New is not greyed.
  bool stored;
  for (int i = l.count(); i < store::kMaxCategories; ++i)
    r.app.categories().add(kCatMemos, "Cat " + std::to_string(i), stored);
  CHECK(l.full());
  CHECK(r.tap(kEditNew.x, kEditNew.y) == Refresh::Fast);
  CHECK(over(r, "category_question") && logged("ui: alert open name=category_limit"));
  renderBoth(r.app, r.t, "categories-limit");
  r.tap(kAskAction.x, kAskAction.y);  // OK
  CHECK(over(r, "edit_categories"));
  // Fifteen lines: Down pages the list.
  // Personal, chosen, is last: in view at the foot. Up pages back.
  CHECK(r.tap(kBarUp, kBarY) == Refresh::Fast && logged("ui: categories page top=1"));
  renderBoth(r.app, r.t, "categories-edit-full");
  CHECK(r.tap(kEditOk.x, kEditOk.y) != Refresh::None);
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  // All of it kept: a restart reads it back.
  store::Collection again("categories", &st.files, categoriesEnv());
  store::Categories back(&again);
  back.add("memos");
  back.add("tasks");
  CHECK(back.load().seeded == 0 && back.list(kCatMemos).body() == l.body());
}

// Inside a memo the picker is the memo's own category; Memo Details holds
// it too (design row 3).
void test_categories_memo_own() {
  TestStore st;
  MemoRig r(&st);
  r.openMemos();
  r.tap(200, kMemoRowY(0));  // the first memo
  CHECK(r.at("screen=memo:1/9"));
  const Point p = pickerAt("Unfiled");
  CHECK(r.tap(p.x, p.y) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=record_category"));
  renderBoth(r.app, r.t, "categories-memo-picker");
  const Point work = pickerItem("Unfiled", kPickerOwn, 4, 2, 1);
  const uint32_t rev = st.memos.at(0).rev;
  CHECK(r.tap(work.x, work.y) != Refresh::None);
  // Moved at once.
  CHECK(logged("ui: memo category id=00000001 category=\"Work\" stored=1"));
  CHECK(memoCategory(st, 1) == 2 && st.memos.at(0).rev == rev + 1);
  // Back in the list, the picker shows what the list showed.
  r.tap(80, 660);  // Done
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  // Under Personal, a memo moved out from inside is gone from the list.
  r.tap(pickerAt("All").x, 28);
  const Point personal = pickerItem("All", kPickerAll, 5, 0, 1);
  r.tap(personal.x, personal.y);
  bool stored;
  MemoBook b(&st.memos);
  b.setCategory(5, 1, stored);
  CHECK(r.at("screen=memos page=1/1 overlay=none category=\"Personal\""));
  r.tap(200, kMemoRowY(0));
  CHECK(r.at("screen=memo:1/1"));
  // Details…: Category, OK, Cancel, Delete….
  CHECK(r.tap(236, 660) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/1 page=1/1 overlay=memo_details"));
  renderBoth(r.app, r.t, "categories-memo-details");
  CHECK(r.tap(kMemoDetailsCategory.x, kMemoDetailsCategory.y) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=details_category"));
  renderBoth(r.app, r.t, "categories-memo-details-list");
  const Point toWork = popupItemAt(8 + 176 + 48, 448 + 96, kPickerOwn, 4, 0, {480, 720}, 1);
  CHECK(r.tap(toWork.x, toWork.y) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/1 page=1/1 overlay=memo_details"));
  // Cancel drops it.
  r.tap(kMemoDetailsCancel.x, kMemoDetailsCancel.y);
  CHECK(memoCategory(st, 5) == 1);
  r.tap(236, 660);
  r.tap(kMemoDetailsCategory.x, kMemoDetailsCategory.y);
  r.tap(toWork.x, toWork.y);
  CHECK(r.tap(kMemoDetailsOk.x, kMemoDetailsOk.y) != Refresh::None);
  CHECK(logged("ui: dialog ok name=memo_details id=00000005 changed=1"));
  CHECK(memoCategory(st, 5) == 2);
  // Numbered in its new category now: Work holds memos 1 and 5.
  CHECK(r.at("screen=memo:2/2"));
  // Delete… asks; Cancel goes back to Details.
  r.tap(236, 660);
  CHECK(r.tap(kMemoDetailsDelete.x, kMemoDetailsDelete.y) == Refresh::Fast);
  CHECK(r.at("screen=memo:2/2 page=1/1 overlay=confirm_delete"));
  r.tap(273, 502);  // Cancel
  CHECK(r.at("screen=memo:2/2 page=1/1 overlay=memo_details"));
  r.tap(kMemoDetailsCancel.x, kMemoDetailsCancel.y);
  // Done: the list still shows Personal, now empty.
  r.tap(80, 660);
  CHECK(r.at("screen=memos page=1/1 overlay=none category=\"Personal\""));
  // Edit Categories… from Details' list, and back to Details.
  r.tap(pickerAt("Personal").x, 28);
  const Point all = pickerItem("Personal", kPickerAll, 5, 1, 0);
  r.tap(all.x, all.y);
  r.tap(200, kMemoRowY(0));
  r.tap(236, 660);
  r.tap(kMemoDetailsCategory.x, kMemoDetailsCategory.y);
  const Point edit = popupItemAt(8 + 176 + 48, 448 + 96, kPickerOwn, 4, 1, {480, 720}, 3);
  r.tap(edit.x, edit.y);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=edit_categories"));
  r.tap(kEditOk.x, kEditOk.y);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=memo_details"));
}

// --- Tasks ---------------------------------------------------------------------------

void test_categories_tasks() {
  TestStore st;
  TaskRig r(&st);
  std::vector<Task> tasks = designTasks();
  tasks[0].category = 2;  // Work: the plumber
  tasks[1].category = 1;  // Personal: the library
  tasks[9].category = 2;  // Work: the water bill
  const std::vector<uint32_t> ids = seedTasks(st, tasks);
  r.openTasks();
  // The same picker as Memos' (row 1b).
  const Point p = pickerAt("All");
  CHECK(r.tap(p.x, p.y) == Refresh::Fast);
  renderBoth(r.app, r.t, "categories-tasks-picker");
  const Point work = pickerItem("All", kPickerAll, 5, 0, 2);
  r.tap(work.x, work.y);
  CHECK(r.at("screen=tasks page=1/1 overlay=none category=\"Work\""));
  renderBoth(r.app, r.t, "categories-tasks-filtered");
  // New while Work shows makes the task in Work.
  r.tap(kTasksNew.x, kTasksNew.y);
  r.showEach = false;
  r.type("order printer paper");
  renderBoth(r.app, r.t, "categories-tasks-new");
  r.tap(kBarKeyboard, kBarY);
  Task made;
  CHECK(TaskBook(&st.tasks).find(ids.back() + 1, made) && made.category == 2);
  CHECK(fieldsText(st.tasks.at(st.tasks.indexOf(made.id)).fields) == "priority: 1\ndone: no\ncategory-number: 2\n");
  // On the card: the name, after Tasks' own lines.
  CHECK(std::string(st.tasks.cardTextOf(st.tasks.at(st.tasks.indexOf(made.id)))).find("done: no\ncategory: Work\n\n") !=
        std::string::npos);

  // Details' Category row, between Due date and Note: no All. On the task
  // just made, the one last tapped.
  r.tap(pickerAt("Work").x, 28);
  const Point all = pickerItem("Work", kPickerAll, 5, 2, 0);
  r.tap(all.x, all.y);
  r.tap(kTasksDetails.x, kTasksDetails.y);
  CHECK(over(r, "task_details"));
  renderBoth(r.app, r.t, "categories-task-details");
  CHECK(r.tap(kDetailsCategory.x, kDetailsCategory.y) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=details_category"));
  renderBoth(r.app, r.t, "categories-task-details-list");
  const Point personal = popupItemAt(8 + 176 + 48, kDetailsTop + 220, kPickerOwn, 4, 1, {480, 720}, 0);
  CHECK(r.tap(personal.x, personal.y) == Refresh::Fast);
  CHECK(over(r, "task_details"));
  r.tap(kDetailsOk.x, kDetailsOk.y);
  char okLine[80];
  std::snprintf(okLine, sizeof(okLine), "ui: dialog ok name=task_details id=%08lx changed=1",
                static_cast<unsigned long>(made.id));
  CHECK(logged(okLine));
  CHECK(storedTask(st, made.id).category == 1);

  // Show Categories (row 4): a Tasks preference, Hidden by default.
  AppPrefs prefs = r.app.appPrefs();
  const int tp = prefs.find("tasks");
  CHECK(prefs.get(tp, kTasksPrefCategories) == 0);
  prefs.set(tp, kTasksPrefCategories, 1);
  r.app.setAppPrefs(prefs);
  renderBoth(r.app, r.t, "categories-tasks-shown");
  // Under one category the column still shows (decided).
  r.tap(pickerAt("All").x, 28);
  r.tap(work.x, work.y);
  renderBoth(r.app, r.t, "categories-tasks-shown-work");

  // Deleting a category moves its tasks to Unfiled, and the list showing
  // it follows them there.
  r.tap(pickerAt("Work").x, 28);
  const Point edit = pickerItem("Work", kPickerAll, 5, 2, 4);
  r.tap(edit.x, edit.y);
  CHECK(r.at("screen=tasks page=1/1 overlay=edit_categories category=\"Work\""));
  r.tap(editLine(1).x, editLine(1).y);
  r.tap(kEditDelete.x, kEditDelete.y);
  CHECK(logged("ui: alert open name=category_delete from=2"));
  r.tap(kAskAction.x, kAskAction.y);
  CHECK(logged("ui: category moved app=tasks from=2 to=0 records=2 stored=1"));
  CHECK(storedTask(st, ids[9]).category == store::kUnfiled);
  r.tap(kEditOk.x, kEditOk.y);
  CHECK(r.at("screen=tasks page=1/") && over(r, "none category=\"Unfiled\""));
}

void test_categories_turned() {
  TestStore st;
  TaskRig r(&st, nullptr, rotatable());
  seedTasks(st, designTasks());
  r.openTasks();
  CHECK(r.tap(kBarTime, kBarY) == Refresh::Full);  // Rotation
  // Turned, the picker at the area's right, 720 px wide.
  const int textX = 720 - 15 - Surface::textWidth(fonts::kBold, "All");
  CHECK(tapSeen(r, textX + 10, 28) == Refresh::Fast);
  CHECK(r.where().find("overlay=popup") != std::string::npos);
  renderBoth(r.app, r.t, "turned-categories-picker");
  // Edit Categories…, centered in the area: six lines.
  const Point edit = popupItemAt(textX, 11, kPickerAll, 5, 0, {720, 480}, 4);
  tapSeen(r, edit.x, edit.y);
  CHECK(r.where().find("overlay=edit_categories") != std::string::npos);
  renderBoth(r.app, r.t, "turned-categories-edit");
  // New: the strip opens beside it, the dialog centered in what is left.
  const int editH = 168 + 6 * 50, editTop = (480 - editH) / 2;
  tapSeen(r, 128 + 24 + 110 + 51, editTop + editH - 72 + 28);
  CHECK(r.where().find("overlay=name_category") != std::string::npos && r.where().find("kb=") != std::string::npos);
  renderBoth(r.app, r.t, "turned-categories-name");
  // Cancel (the dialog 232 px tall, centered beside the strip), then OK.
  tapSeen(r, 2 + 156 + 70, (480 - 232) / 2 + 232 - 72 + 28);
  CHECK(r.where().find("overlay=edit_categories") != std::string::npos && r.where().find(" kb=") == std::string::npos);
  tapSeen(r, 128 + 24 + 51, editTop + editH - 72 + 28);
  CHECK(r.where().find("overlay=none") != std::string::npos);
  // Show Categories turned: the column costs little of the 720 px.
  AppPrefs prefs = r.app.appPrefs();
  prefs.set(prefs.find("tasks"), kTasksPrefCategories, 1);
  r.app.setAppPrefs(prefs);
  renderBoth(r.app, r.t, "turned-categories-tasks-shown");
  // Fifteen categories: the picker's 18 choices in two columns of 48 px
  // rows, to fit in 480 px.
  bool stored;
  for (char c = 'A'; c < 'A' + 13; ++c) r.app.categories().add(kCatTasks, std::string("Category ") + c, stored);
  CHECK(r.app.categories().list(kCatTasks).full());
  CHECK(tapSeen(r, textX + 10, 28) == Refresh::Fast);
  renderBoth(r.app, r.t, "turned-categories-picker-full");
  std::vector<std::string> names = {"All"};
  for (int i = 0; i < 15; ++i) names.push_back(r.app.categories().list(kCatTasks).at(i).name);
  names.push_back("Unfiled");
  names.push_back("Edit Categories…");
  std::vector<const char*> items;
  for (const std::string& n : names) items.push_back(n.c_str());
  CHECK(chrome::popupItemHeight(18, {720, 480}) == 48 && chrome::popupColumnRows(18, {720, 480}, 48) == 9);
  const Rect box = chrome::popupRect(textX - 24, 11 - 21, items.data(), 18, {720, 480}, 48);
  CHECK(box.y >= 4 && box.bottom() <= 480 - 8 && box.right() <= 720 - 8);
  CHECK(tapSeen(r, box.x + box.w * 3 / 4, box.y + 6 + 48 * 8 + 24) != Refresh::None);  // Edit Categories…
  CHECK(r.where().find("overlay=edit_categories") != std::string::npos);
}

// Memos turned: the picker, a list showing one category, Edit
// Categories, Delete's question, the limit and Memo Details, centered in
// the 720 x 480 area.
void test_categories_turned_memos() {
  TestStore st;
  MemoRig r(rotatable(), &st, nullptr);
  {
    bool stored;
    MemoBook b(&st.memos);
    b.setCategory(1, 2, stored);
    b.setCategory(4, 2, stored);
  }
  r.openMemos();
  CHECK(r.tap(kBarTime, kBarY) == Refresh::Full);  // Rotation
  const int textX = 720 - 15 - Surface::textWidth(fonts::kBold, "All");
  CHECK(tapSeen(r, textX + 10, 28) == Refresh::Fast);
  renderBoth(r.app, r.t, "turned-categories-memos-picker");
  const Point work = popupItemAt(textX, 11, kPickerAll, 5, 0, {720, 480}, 2);
  tapSeen(r, work.x, work.y);
  CHECK(r.where().find("category=\"Work\"") != std::string::npos);
  renderBoth(r.app, r.t, "turned-categories-memos-filtered");
  // Edit Categories: six lines, 468 px tall from y 6, centered across.
  const int textXWork = 720 - 15 - Surface::textWidth(fonts::kBold, "Work");
  tapSeen(r, textXWork + 10, 28);
  const Point edit = popupItemAt(textXWork, 11, kPickerAll, 5, 2, {720, 480}, 4);
  tapSeen(r, edit.x, edit.y);
  CHECK(r.where().find("overlay=edit_categories") != std::string::npos);
  const int buttonY = 6 + 468 - 72 + 28;
  tapSeen(r, 128 + 16 + 330 + 51, buttonY);  // Delete…, on Work
  CHECK(r.where().find("overlay=category_question") != std::string::npos);
  renderBoth(r.app, r.t, "turned-categories-delete");
  // 296 px tall, centered: Cancel.
  tapSeen(r, 128 + 16 + 156 + 70, (480 - 296) / 2 + 296 - 72 + 28);
  CHECK(r.where().find("overlay=edit_categories") != std::string::npos);
  bool stored;
  for (int i = 2; i < store::kMaxCategories; ++i) r.app.categories().add(kCatMemos, "Cat " + std::to_string(i), stored);
  tapSeen(r, 128 + 16 + 110 + 51, buttonY);  // New
  CHECK(r.where().find("overlay=category_question") != std::string::npos);
  renderBoth(r.app, r.t, "turned-categories-limit");
  tapSeen(r, 128 + 16 + 70, (480 - 296) / 2 + 296 - 72 + 28);  // OK
  tapSeen(r, 128 + 16 + 51, buttonY);  // OK
  CHECK(r.where().find("overlay=none") != std::string::npos);
  // Memo Details, from a memo of Work's.
  tapSeen(r, 200, listRowY(0));
  CHECK(r.at("screen=memo:1/2"));
  tapSeen(r, 162 + 75, 480 - 72 + 28);  // Details…
  CHECK(r.where().find("overlay=memo_details") != std::string::npos);
  renderBoth(r.app, r.t, "turned-categories-memo-details");
}

// The category showing is kept with the rest of where the app was left,
// across Home, sleep and a restart.
void test_categories_reopen() {
  TestStore st;
  MemoRig r(&st);
  r.openMemos();
  r.tap(pickerAt("All").x, 28);
  const Point work = pickerItem("All", kPickerAll, 5, 0, 2);
  r.tap(work.x, work.y);
  r.key(Key::BottomButton);  // Home
  CHECK(logged("ui: app state save app=memos memo=00000000 offset=0 typing=0 list_page=1 changed=1 why=home"));
  CHECK(r.app.appPrefs().get(r.app.appPrefs().find("memos", AppPrefsKind::Unsaved), 4) == 3);  // Work's 2, plus one
  r.openMemos();
  CHECK(r.at("screen=memos page=1/1 overlay=none category=\"Work\""));
  // Tasks the same way.
  r.key(Key::BottomButton);
  r.tap(kCell(2), kRow(1));
  r.after();
  r.tap(pickerAt("All").x, 28);
  const Point personal = pickerItem("All", kPickerAll, 5, 0, 1);
  r.tap(personal.x, personal.y);
  CHECK(r.at("screen=tasks page=1/1 overlay=none category=\"Personal\""));
  // A deep sleep: the App made again at boot, from the state saved.
  r.app.sleep(r.t += 1000, 80);
  const ResumeState rs = r.app.resumeState(r.t);
  const AppPrefs saved = r.app.appPrefs();
  MemoRig b(&st);
  b.app.setAppPrefs(saved);
  b.app.restore(rs, b.t, rs.clockMs);
  CHECK(b.at("screen=tasks page=1/1 overlay=none category=\"Personal\""));
  b.key(Key::BottomButton);
  b.openMemos();
  CHECK(b.at("screen=memos page=1/1 overlay=none category=\"Work\""));
  // A category deleted since shows All.
  bool stored;
  b.app.categories().remove(kCatMemos, 2, stored);
  b.key(Key::BottomButton);
  b.openMemos();
  CHECK(b.at("screen=memos page=1/1 overlay=none") && b.where().find("category=") == std::string::npos);
}

// Import's summary says what it made of names the device did not know.
void test_categories_import_summary() {
  TestStore st;
  TestStorage storage(fake_card::Mode::Fat32, &st);
  MemoRig r(&st, &storage);
  settingsApp = &r.app;
  storage.categories = &r.app.categories();
  storage.boot();
  const auto& cf = storage.fake.files[store::kCategoriesFile];
  CHECK(std::string(cf.begin(), cf.end()).find("memos: Personal\nmemos: Work\n") != std::string::npos);
  // A file on the card naming a category the device does not have.
  storage.fake.files["/pxos/memos/garden.txt"] = std::vector<uint8_t>();
  store::Record g;
  g.id = 0x0a0a0a01;
  g.rev = 1;
  store::Field f;
  f.key = store::Text("category");
  f.value = store::Text("Garden");
  g.fields.push_back(f);
  g.body = "Seeds to buy";
  g.hash = store::contentHash(g.fields, g.body);
  const std::string t(store::cardText(g));
  storage.fake.files["/pxos/memos/garden.txt"] = std::vector<uint8_t>(t.begin(), t.end());
  openStoragePanel(r);
  r.tap(kScrollDownX, kScrollDownY);
  r.tap(storeImport().x, storeImport().y);
  r.pump(storage);
  CHECK(r.at("screen=prefs:storage page=2/2 overlay=confirm_import"));
  r.tap(107, 572);  // Import
  r.pump(storage);
  r.pump(storage);
  CHECK(r.at("screen=prefs:storage page=2/2 overlay=alert"));
  CHECK(logged("ui: category new app=memos number=3 name=\"Garden\""));
  renderBoth(r.app, r.t, "categories-import-done");
  CHECK(r.app.categories().list(kCatMemos).findName("Garden"));
  settingsApp = nullptr;
}
