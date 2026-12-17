#!/bin/sh
# Restarts the interface (used after a language change)
systemd-run --no-block --collect systemctl restart essway.service
