#!/bin/bash
docker exec -i pg psql -U postgres -qAt -c "$1" 2>&1
