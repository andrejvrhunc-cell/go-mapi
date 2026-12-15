//go:build !windows

package main

func configureSystemProxy() {
	// Keep the default Go proxy behaviour on other systems.
}
