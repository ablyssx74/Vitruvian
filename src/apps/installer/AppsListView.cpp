/*
 * All rights reserved. Distributed under the terms of the MIT License.
 */

#include "AppsListView.h"

#include <ControlLook.h>
#include <Font.h>
#include <Window.h>

#include <stdio.h>


AppItem::AppItem(const RecommendedApp& app, bool checked)
	:
	BListItem(),
	fApp(app),
	fChecked(checked),
	fEnabled(true),
	fAscent(0),
	fDescent(0)
{
}


void
AppItem::Update(BView* owner, const BFont* font)
{
	BListItem::Update(owner, font);
	font_height fh;
	font->GetHeight(&fh);
	fAscent = fh.ascent;
	fDescent = fh.descent + fh.leading;
	// two lines (name, description) and some air
	SetHeight(2 * (fh.ascent + fh.descent + fh.leading) + 8);
}


void
AppItem::DrawItem(BView* owner, BRect frame, bool complete)
{
	rgb_color back = ui_color(IsSelected() ? B_LIST_SELECTED_BACKGROUND_COLOR
		: B_LIST_BACKGROUND_COLOR);
	rgb_color text = ui_color(IsSelected() ? B_LIST_SELECTED_ITEM_TEXT_COLOR
		: B_LIST_ITEM_TEXT_COLOR);
	if (!fEnabled)
		text = tint_color(text, B_DISABLED_LABEL_TINT);

	owner->SetLowColor(back);
	owner->FillRect(frame, B_SOLID_LOW);

	float line = fAscent + fDescent;
	float box = line;
	BRect check(frame.left + 6, frame.top + 4, frame.left + 6 + box,
		frame.top + 4 + box);
	uint32 flags = 0;
	if (fChecked)
		flags |= BControlLook::B_ACTIVATED;
	if (!fEnabled)
		flags |= BControlLook::B_DISABLED;
	BRect clip(check);
	be_control_look->DrawCheckBox(owner, check, clip, back, flags);

	float x = frame.left + 6 + box + 8;
	float sizeWidth = 0;
	BString size;
	if (fApp.sizeMB > 0) {
		size.SetToFormat("%d MB", (int)fApp.sizeMB);
		sizeWidth = owner->StringWidth(size.String());
	}

	BFont font;
	owner->GetFont(&font);
	owner->SetHighColor(text);
	owner->SetFont(be_bold_font);
	font_height bh;
	be_bold_font->GetHeight(&bh);
	owner->DrawString(fApp.label.String(),
		BPoint(x, frame.top + 4 + bh.ascent));
	owner->SetFont(&font);

	if (sizeWidth > 0) {
		owner->DrawString(size.String(),
			BPoint(frame.right - 8 - sizeWidth, frame.top + 4 + fAscent));
	}

	rgb_color soft = tint_color(text, B_LIGHTEN_1_TINT);
	if (IsSelected())
		soft = text;
	else
		soft = mix_color(text, back, 110);
	owner->SetHighColor(soft);
	BString description(fApp.description);
	owner->TruncateString(&description, B_TRUNCATE_END,
		frame.right - 8 - x);
	owner->DrawString(description.String(),
		BPoint(x, frame.top + 4 + line + fAscent));
}


AppsListView::AppsListView(const char* name)
	:
	BListView(name, B_SINGLE_SELECTION_LIST)
{
}


void
AppsListView::MouseDown(BPoint where)
{
	int32 index = IndexOf(where);
	BListView::MouseDown(where);
	if (index < 0)
		return;
	AppItem* item = dynamic_cast<AppItem*>(ItemAt(index));
	if (item == NULL || !item->Enabled())
		return;
	item->SetChecked(!item->Checked());
	InvalidateItem(index);
	if (Window() != NULL)
		Window()->PostMessage(MSG_APPS_CHANGED);
}


void
AppsListView::KeyDown(const char* bytes, int32 numBytes)
{
	if (numBytes == 1 && bytes[0] == B_SPACE) {
		int32 index = CurrentSelection();
		AppItem* item = index >= 0
			? dynamic_cast<AppItem*>(ItemAt(index)) : NULL;
		if (item != NULL && item->Enabled()) {
			item->SetChecked(!item->Checked());
			InvalidateItem(index);
			if (Window() != NULL)
				Window()->PostMessage(MSG_APPS_CHANGED);
		}
		return;
	}
	BListView::KeyDown(bytes, numBytes);
}


void
AppsListView::SetAll(bool checked)
{
	for (int32 i = 0; i < CountItems(); i++) {
		AppItem* item = dynamic_cast<AppItem*>(ItemAt(i));
		if (item != NULL && item->Enabled())
			item->SetChecked(checked);
	}
	Invalidate();
	if (Window() != NULL)
		Window()->PostMessage(MSG_APPS_CHANGED);
}


void
AppsListView::SetItemsEnabled(bool enabled)
{
	for (int32 i = 0; i < CountItems(); i++) {
		AppItem* item = dynamic_cast<AppItem*>(ItemAt(i));
		if (item != NULL)
			item->SetEnabled(enabled);
	}
	Invalidate();
}
