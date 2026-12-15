package main

import (
	"net/url"
	"strings"

	wruntime "github.com/wailsapp/wails/v2/pkg/runtime"
)

func (a *App) openGmailDraft(draftID string) {
	if a.ctx == nil || gmailBaseURLOverride != "" {
		return
	}

	draftID = strings.TrimSpace(draftID)
	if draftID == "" {
		logError("Gmail draft opening: missing draft ID")
		return
	}

	status := a.GetAuthStatus()
	email := strings.TrimSpace(status.Email)

	if email == "" {
		logError("Gmail draft opening: missing account email")
		return
	}

	gmailURL := "https://mail.google.com/mail/u/" +
		url.PathEscape(email) +
		"/#drafts?compose=" +
		url.QueryEscape(draftID)

	wruntime.BrowserOpenURL(a.ctx, gmailURL)
	logInfo("Gmail draft opening requested")
}
