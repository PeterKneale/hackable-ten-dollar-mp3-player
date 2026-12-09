# dev helper: render one still: sh diagrams/r1.sh file.py Scene name
export HOME=/tmp; cd diagrams && manim -qh -s --format png --media_dir /tmp/m --disable_caching -v WARNING "$1" "$2" && cp "$(find /tmp/m/images -name "$2*.png"|head -1)" "/manim/assets/diagrams/$3.png"
