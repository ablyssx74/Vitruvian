/*
 * A scrollable list of the recommended apps, one checkbox per row.
 * All rights reserved. Distributed under the terms of the MIT License.
 */
#ifndef APPS_LIST_VIEW_H
#define APPS_LIST_VIEW_H


#include <ListItem.h>
#include <ListView.h>
#include <String.h>

#include <vector>

#include "StatelessApps.h"


const uint32 MSG_APPS_CHANGED = 'iAPC';


class AppItem : public BListItem {
public:
								AppItem(const RecommendedApp& app,
									bool checked);

	virtual	void				DrawItem(BView* owner, BRect frame,
									bool complete = false);
	virtual	void				Update(BView* owner, const BFont* font);

			const RecommendedApp&	App() const { return fApp; }
			bool				Checked() const { return fChecked; }
			void				SetChecked(bool checked)
									{ fChecked = checked; }
			void				SetEnabled(bool enabled)
									{ fEnabled = enabled; }
			bool				Enabled() const { return fEnabled; }

private:
			RecommendedApp		fApp;
			bool				fChecked;
			bool				fEnabled;
			float				fAscent;
			float				fDescent;
};


// Clicking a row, or Space on the selected row, toggles it and tells the
// window (MSG_APPS_CHANGED).
class AppsListView : public BListView {
public:
								AppsListView(const char* name);

	virtual	void				MouseDown(BPoint where);
	virtual	void				KeyDown(const char* bytes, int32 numBytes);

			void				SetAll(bool checked);
			void				SetItemsEnabled(bool enabled);
};


#endif	// APPS_LIST_VIEW_H
