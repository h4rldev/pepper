#!/usr/bin/env bash
set -euo pipefail

export LC_ALL=C

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"

rm -rf doc/docbook
mkdir -p doc
doxygen Doxyfile

convert() {
  sed -E \
    -e 's|<\?linebreak\?>|\n|g' \
    -e 's|<link[^>]*>([^<]*)</link>\1|\1|g' \
    -e 's|<link[^>]*>||g' \
    -e 's|</link>||g' \
    -e 's|<indexterm>.*</indexterm>||g' \
    -e 's|<anchor[^>]*/>||g' \
    -e 's|\\\\endiskip|\\|g' \
    -e 's|<literallayout><computeroutput>|<programlisting language="c">|g' \
    -e 's|</computeroutput></literallayout>|</programlisting>|g' \
    -e 's|<informaltable frame="all">|<para><emphasis role="strong">Enumerator</emphasis></para><informaltable frame="all">|g' \
    -e '/<title>Enumerator<\/title>/d' "$1" \
  | pandoc -f docbook -t gfm --wrap=none \
  | awk '
    BEGIN { in_title = 0; section = ""; blank = 0; skip_sep = 0 }
    /^<div class="formalpara">$/ { next }
    /^<div data-wrapper="[^"]*" role="strong">$/ { in_title = 1; next }
    /^<div class="title">$/ { in_title = 1; next }
    /^<\/div>$/ { next }
    /^<!-- -->$/ { next }
    in_title && /^[[:space:]]*$/ { next }
    in_title {
      print "**" $0 "**"
      section = $0
      in_title = 0
      blank = 0
      next
    }
    /^\*\*(.*)\*\*$/ {
      section = $0
      gsub(/^\*\*|\*\*$/, "", section)
      blank = 0
      print
      next
    }
    skip_sep && /^\|[-:| ]+\|$/ { skip_sep = 0; next }
    /^\|[[:space:]]+\|[[:space:]]+\|$/ && section == "Parameters" {
      print "| Parameter | Description |"
      print "|-----------|-------------|"
      skip_sep = 1
      blank = 0
      next
    }
    /^\|[[:space:]]+\|[[:space:]]+\|$/ && section == "Enumerator" {
      print "| Enumerator | Description |"
      print "|------------|-------------|"
      skip_sep = 1
      blank = 0
      next
    }
    /^[[:space:]]*$/ {
      if (blank) next
      blank = 1
      print
      next
    }
    {
      blank = 0
      print
    }
  ' \
  | sed -E -e 's/\\\[([^]]+)\\\]\(([^)]+)\)/[\1](\2)/g' -e $'s/\xc2\xa0/ /g'
}

slugify() {
  printf '%s' "$1" \
    | tr '[:upper:]' '[:lower:]' \
    | sed -E 's/[^a-z0-9]+/-/g; s/^-+//; s/-+$//'
}

xml_title() {
  sed -n -E 's/.*<title>(.*)<\/title>.*/\1/p' "$1" | head -n 1
}

header_slug() {
  local path
  path=$(xml_title "$1")
  path=${path% File Reference}
  path=${path#include/}
  path=${path%.h}
  slugify "$path"
}

struct_slug() {
  local name
  name=$(xml_title "$1")
  name=${name% Struct Reference}
  slugify "$name"
}

rm -rf docs/api
mkdir -p docs/api/headers docs/api/structs

convert doc/docbook/mainpage.xml > docs/api/mainpage.md

for f in doc/docbook/*_8h.xml; do
  slug=$(header_slug "$f")
  convert "$f" > "docs/api/headers/$slug.md"
done

for f in doc/docbook/struct*.xml; do
  slug=$(struct_slug "$f")
  convert "$f" > "docs/api/structs/$slug.md"
done
