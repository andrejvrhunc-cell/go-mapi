//go:build windows

package main

import (
	"context"
	"fmt"
	"net"
	"net/http"
	"net/url"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"sync"
	"syscall"
	"time"
)

type proxyCacheEntry struct {
	proxy *url.URL
	until time.Time
}

var proxyCache = struct {
	sync.Mutex
	entries map[string]proxyCacheEntry
}{
	entries: make(map[string]proxyCacheEntry),
}

func configureSystemProxy() {
	transport, ok := http.DefaultTransport.(*http.Transport)
	if !ok {
		logError("proxy: unsupported default transport")
		return
	}

	transport = transport.Clone()
	transport.Proxy = windowsSystemProxy
	http.DefaultTransport = transport

	logInfo("proxy: Windows system proxy enabled")
}

func windowsSystemProxy(req *http.Request) (*url.URL, error) {
	host := req.URL.Hostname()

	if strings.EqualFold(host, "localhost") {
		return nil, nil
	}

	if ip := net.ParseIP(host); ip != nil && ip.IsLoopback() {
		return nil, nil
	}

	// Explicit environment settings take precedence.
	for _, key := range []string{
		"HTTP_PROXY", "HTTPS_PROXY",
		"http_proxy", "https_proxy",
	} {
		if os.Getenv(key) != "" {
			return http.ProxyFromEnvironment(req)
		}
	}

	cacheKey := req.URL.Scheme + "://" + req.URL.Host

	proxyCache.Lock()
	entry, found := proxyCache.entries[cacheKey]
	proxyCache.Unlock()

	if found && time.Now().Before(entry.until) {
		return entry.proxy, nil
	}

	proxy, err := resolveWindowsProxy(req)
	if err != nil {
		logError("proxy: resolution failed for %s: %v",
			host, err)
		return nil, err
	}

	proxyCache.Lock()
	proxyCache.entries[cacheKey] = proxyCacheEntry{
		proxy: proxy,
		until: time.Now().Add(60 * time.Second),
	}
	proxyCache.Unlock()

	if proxy == nil {
		logInfo("proxy: %s -> DIRECT", host)
	} else {
		logInfo("proxy: %s -> %s", host, proxy.Host)
	}

	return proxy, nil
}

func resolveWindowsProxy(req *http.Request) (*url.URL, error) {
	ctx, cancel := context.WithTimeout(
		req.Context(), 8*time.Second,
	)
	defer cancel()

	systemRoot := os.Getenv("SystemRoot")
	if systemRoot == "" {
		return nil, fmt.Errorf("SystemRoot is missing")
	}

	powershell := filepath.Join(
		systemRoot,
		"System32",
		"WindowsPowerShell",
		"v1.0",
		"powershell.exe",
	)

	script := `
$ErrorActionPreference = 'Stop'
$uri = [Uri]$env:GOMAPI_PROXY_TARGET
$p = [System.Net.WebRequest]::GetSystemWebProxy()

if ($p.IsBypassed($uri)) {
    [Console]::WriteLine('DIRECT')
} else {
    $result = $p.GetProxy($uri)

    if ($null -eq $result -or $result -eq $uri) {
        [Console]::WriteLine('DIRECT')
    } else {
        [Console]::WriteLine($result.AbsoluteUri)
    }
}
`

	cmd := exec.CommandContext(
		ctx,
		powershell,
		"-NoLogo",
		"-NoProfile",
		"-NonInteractive",
		"-Command",
		script,
	)

	cmd.SysProcAttr = &syscall.SysProcAttr{
		HideWindow:    true,
		CreationFlags: 0x08000000,
	}

	cmd.Env = append(
		os.Environ(),
		"GOMAPI_PROXY_TARGET="+req.URL.String(),
	)

	output, err := cmd.Output()
	if err != nil {
		return nil, fmt.Errorf(
			"Windows proxy resolver: %w", err,
		)
	}

	result := strings.TrimSpace(string(output))

	if result == "DIRECT" {
		return nil, nil
	}

	proxyURL, err := url.Parse(result)
	if err != nil || proxyURL.Host == "" {
		return nil, fmt.Errorf("invalid system proxy response")
	}

	if proxyURL.Scheme != "http" &&
		proxyURL.Scheme != "https" {
		return nil, fmt.Errorf("unsupported proxy scheme")
	}

	return proxyURL, nil
}
