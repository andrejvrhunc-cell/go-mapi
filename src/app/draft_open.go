package main

import (
	"net/url"
	"strings"

	wruntime "github.com/wailsapp/wails/v2/pkg/runtime"
)

func (a *App) openGmailDraft(result string) {
	if a.ctx == nil || gmailBaseURLOverride != "" {
		return
	}

	parts := strings.SplitN(result, "|", 3)

	messageID := ""

	if len(parts) > 1 {
		messageID = strings.TrimSpace(parts[1])
	}

	status := a.GetAuthStatus()
	email := strings.TrimSpace(status.Email)

	if email == "" {
		logError("Gmail draft opening: missing account email")
		return
	}

	gmailURL := "https://mail.google.com/mail/?authuser=" +
		url.QueryEscape(email) +
		"#drafts"

	if messageID != "" {
		gmailURL += "/" + url.PathEscape(messageID)
	}

	wruntime.BrowserOpenURL(a.ctx, gmailURL)
	if messageID == "" {
		logInfo("Gmail draft opening: message ID missing")
	} else {
		logInfo("Gmail draft opening: message ID present")
	}
	logInfo("Gmail draft opening requested: %s", gmailURL)
}
