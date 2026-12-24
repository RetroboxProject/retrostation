# Takes the texts to translate out of the code (emulationstation2.pot) and adds the new ones to every language, which the program
# reads as they are (see LocaleES.cpp). It needs gettext, and changes the files of this folder.
file(GLOB PO_FILES ${CMAKE_CURRENT_SOURCE_DIR}/lang/*/LC_MESSAGES/emulationstation2.po)
set(POT ${CMAKE_CURRENT_SOURCE_DIR}/emulationstation2.pot)

add_custom_target(i18n COMMENT "Updating the texts to translate")
add_custom_command(TARGET i18n COMMAND find "${CMAKE_SOURCE_DIR}/es-app" "${CMAKE_SOURCE_DIR}/es-core" -name "*.cpp" -o -name "*.h" | sort |
	xgettext --add-comments=TRANSLATION -f - -o ${POT} --no-location --keyword=_)
add_custom_command(TARGET i18n COMMAND sed -i "/^\"POT-Creation-Date:/d" ${POT} VERBATIM)
foreach(PO_FILE ${PO_FILES})
	add_custom_command(TARGET i18n COMMAND msgmerge -U --backup=none --no-fuzzy-matching ${PO_FILE} ${POT})
	add_custom_command(TARGET i18n COMMAND msgfmt -o /dev/null ${PO_FILE} --statistics)
endforeach()
