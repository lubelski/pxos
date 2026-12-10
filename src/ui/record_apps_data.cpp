// Made by scripts/embed_record_apps.sh from apps/*.txt. Do not edit.
#include "record_schema.h"
namespace ui {
const char* const kRecordAppFiles[] = {
R"APP(# Contacts: names, numbers and addresses. This file is the whole app.
app: Contacts
categories: Personal, Work

field: name text
field: company text
field: mobile phone
field: work phone
field: home phone
field: email text
field: street text
field: city text
field: note note

title: name or company
list: title, mobile or work or home
sort: title
)APP",
R"APP(# Expenses: what was spent, when, and whether it has been claimed.
app: Expenses
one: expense
categories: Trips, Office

field: date date today
field: type choice Meal, Travel, Lodging, Supplies, Phone, Other
field: amount number 2 decimals
field: paid-to text "Paid to"
field: receipt yes-no
field: claimed yes-no
field: note note

title: type
list: claimed, date, title, amount
sort: date reverse
)APP",
};
const int kRecordAppFileCount = sizeof(kRecordAppFiles) / sizeof(kRecordAppFiles[0]);
}  // namespace ui
