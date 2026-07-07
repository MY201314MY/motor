path=`pwd`
project=${path}

BOARD=b_g431b_esc1

west build -p --build-dir ${path}/build \
    --board ${BOARD} ${project} --no-sysbuild \
    -DCONF_FILE:STRING="${project}/prj.conf;" \
    -DBOARD_ROOT="${path}"
