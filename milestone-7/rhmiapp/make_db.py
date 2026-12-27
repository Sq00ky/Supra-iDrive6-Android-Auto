#!/usr/bin/env python3
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Builds NbtAad_ALL_Texts.zip (<lang>.txt with "id=text" lines, same format as BMW's PluginsCoded apps)
# and NbtAad_ALL_Images.zip (<imageId>.png).
import os, zipfile
HERE = os.path.dirname(os.path.abspath(__file__))
LANGS = {"de": "Deutsch", "en-UK": "English (UK)", "en-US": "English (US)", "es-ES": "Espanol", "es-US": "Espanol (US)",
         "fr-FR": "Francais", "fr-CA": "Francais (CA)", "it": "Italiano", "pt": "Portugues", "ru": "Русский", "pl": "Polski", "hu": "Hungarian", "tr": "Turkce"}
ABOUT = ("NBT-AAD: native wireless Android Auto\\nDeveloped by nanaisu\\n"
         "Contributors: @houssems, @tom-pryor, @dn00, @sabifa,\\n"
         "@ryanriccio1, @pstryju, @owenashurst, @BobW5, @DreckSoft, @FreZZZeR, @LeongKY, @ryseek\\n"
         "github.com/Sq00ky/Supra-iDrive6-Android-Auto\\n"
         "Free of charge. If you paid for it, you were scammed.")
TEXTS = {1: "Android Auto", 2: "Android Auto: Connecting...",   # 2 = entry text while nbt-aad is connecting
         # Android Auto menu (hmiState 10): row 1 changes with the daemon state (10 / 13 / 14)
         10: "Start Android Auto", 11: "Force Stop", 12: "Restart", 13: "Connecting...", 14: "Open Android Auto",
         # 15 = "start at boot" checkbox, 16 = About row / page title, 17 = About page text (hmiState 12): a Richtext
         # list wraps it to the screen width; "\n" (backslash + n in the .txt) is a line break, as in BMW's own
         # ActiveSeating text 88. English only.
         15: "Start automatically", 16: "About", 18: "Save logs to USB",   # 18 = log checkbox (rhmiapp-10)
         19: "MENU key opens iDrive",   # 19 = MENU key checkbox (rhmiapp-14)
         20: "Show driving mode changes",   # 20 = driving mode checkbox (rhmiapp-21)
         21: "Show navigation in HUD/gauge cluster",   # 21 = cluster/HUD arrows checkbox (kombi_nav); renamed in
         45: "Version",                               # rhmiapp-55 to say what it does across cluster + HUD
         46: "Show directions at any distance",       # 45 = Version row/page title, 46 = the old "at any distance" box
                                                      # (replaced by the Show directions page, 100020..100024)
         47: "Disable logging (performance test)",     # 47 = no-log checkbox (rhmiapp-56); env NBT_NO_LOG wins
         100004: "Cluster map profile", 100005: "Off", 100006: "Automatic", 100007: "Toyota Supra (J29)", 100008: "BMW G30",
         100001: "Rolls-Royce IC High HUD", 100002: "BMW F-series 6WB HUD",
         100003: "BMW F-series 6WB HUD (NBT layout)",
         100009: "Cluster panel", 100010: "Day and time when no song plays",   # Cluster panel page (state 20) and its day/time box
         100011: "Media card style", 100012: "Media card instead of map (needs Cluster map profile)", 100013: "Minimal", 100014: "Square art",   # media card style page (state 21)
         100015: "Connection", 100016: "Audio", 100017: "Screen & controls", 100018: "Cluster & HUD",
         100019: "Diagnostics",   # 100015-100019 = the five Settings submenu rows / page titles (rhmiapp-107)
         100020: "Show directions", 100021: "Like iDrive navigation (default)", 100022: "Shortly before the turn",
         100023: "In the last mile", 100024: "At any distance",   # Show directions page (state 27): row/title + choices
         100025: "Display density (DPI)", 100026: "+10 DPI", 100027: "-10 DPI", 100028: "+1 DPI", 100029: "-1 DPI",
         100030: "Reset to default", 100031: "Type a value", 100032: "+5 DPI", 100033: "-5 DPI",   # Display density page (state 28): row/title, the four steps, reset
         100034: "Controller buttons", 100035: "Standard layout", 100036: "ID4 layout",   # Controller buttons (state 30, #474)
         100037: "Call", 100038: "Media", 100039: "Navigation", 100040: "Play / Pause", 100041: "Next track",
         100042: "Previous track", 100043: "Voice assistant", 100044: "iDrive only, not Android Auto",   # its functions (31-38)
         100045: "Press the controller button you want for this.\\nNote: iDrive will first open that button's own screen, then this menu comes back.\\nBACK or MENU: cancel",
         100046: "Saved.\\nBACK: back to the list",   # 100045 / 100046 = press-a-button page text (Richtext list, \n = line)
         100047: "Temperatures instead of map", 100048: "Temperatures in Fahrenheit",   # Cluster panel: the
         100049: "Media card before navigation",   # temperatures page and the cluster picture's priority
         100054: "BMW G-series",   # HUD profiles: NBT_CLUSTER=g30 (#472), the Ethernet KOMBI of a G-series car
         53: "Disable Entertainment audio source",   # 53 = native audio: ticked = browser source instead of Entertainment (default off)
         52: "Nav prompts mixed into Music",   # 52 = native audio: ticked = prompts in the music mix (default off)
         51: "Switch 2 Finger Gesture to Mute",   # 51 = gesture checkbox (native audio; 50 is kept for PR #285)
         57: "Show iDrive radio in Android Auto",   # 57 = radio tile checkbox (opt-in: DAB/FM in the AA media tile)
         58: "Entertainment audio at 48 kHz",   # 58 = native audio: ticked = Entertainment input at 48 kHz (default 44.1)
         49: "Song title in gauge cluster",   # 49 = now-playing checkbox (kombi_nav idle text, 6WA street line)
         48: "Prompts on car radio (BT, beta)",     # 48 = BT speech checkbox (rhmiapp-66)
         # 400 / 404-406 = the HUD profile row, page title and choices; BMW G-series is 100054.
         400: "HUD profiles",
         404: "Toyota Supra (J29)",   # was "G Series/Supra" until BMW G-series got its own choice (#472)
         405: "F-series (6WA)",
         406: "6WB (no driver yet)",
         408: "F-Series (6WA-F15)",
         409: "F-Series (6WA-F30)",
         407: "Extended character set in HUD",   # 407 = 6WA HUD: Hangul/CJK/Cyrillic/... street names (default on)
         22: "Show iDrive warnings",   # 22 = iDrive warnings checkbox (rhmiapp-32)
         23: "Settings",   # 23 = Settings row (hmiState 10) / page title (hmiState 14), rhmiapp-39
         24: "Android Auto over USB",   # 24 = USB checkbox on the Settings page (rhmiapp-40)
         25: "Use Phone GPS",   # 25 = phone GPS checkbox on the Settings page (rhmiapp-44)
         26: "Use WiFi Direct Network (own password)",   # 26 = Wi-Fi Direct only checkbox on the Settings page (rhmiapp-44)
         27: "Use Native Audio instead of Bluetooth",   # 27 = browser audio checkbox (rhmiapp-45)
         28: "Native Functionality Media Controls Restore (beta)",   # 28 = steering-wheel media keys checkbox (rhmiapp-45)
         # 29-31 = the PF rows on the Settings page, 32-43 = their step / result texts (rhmiapp-47)
         29: "Install PF Rules", 30: "Check PF Rules", 31: "Uninstall PF Rules",
         32: "Writing rules...", 33: "Rules successfully written", 34: "Rules active",
         35: "Checking rules...", 36: "Rules in place", 37: "Rules in place, not active", 38: "Rules not in place",
         39: "Removing rules...", 40: "Rules successfully removed", 41: "Packet filter off, as before",
         42: "Done, not active - see log", 43: "Failed - see log",
         # 320-325 = the entry row and the Start row carry the daemon state (rhmiapp-98).
         320: "Android Auto",
         321: "Connecting to the phone...",
         322: "Connected",
         323: "Waiting for the phone",
         324: "Android Auto: no Wi-Fi Direct, use USB",
         325: "Android Auto: no CarPlay network, using Wi-Fi Direct",
         326: "Waiting for phone on CarPlay Wi-Fi",
         327: "No CarPlay: enable WiFi Direct",
         328: "No CarPlay or WiFi Direct: use USB",
         329: "Connected over Wi-Fi",
         330: "Connected over USB",
         331: "Connecting to the phone...",
         332: "Waiting for phone over USB",
         333: "Waiting: CarPlay Wi-Fi",
         334: "No CarPlay: enable WiFi Direct",
         # 335-338 (rhmiapp-100): the network really offered, and why a waiting phone is stuck.
         335: "Waiting for phone on Wi-Fi Direct",
         336: "No Bluetooth link: forget phone in car, pair again",
         337: "Phone not on Wi-Fi: forget phone in car, pair again",
         338: "Car refused phone: see coding-requirements.md (GitHub)",
         339: "Waiting for Bluetooth device",   # 339 = no phone on Bluetooth (rhmiapp-90)
         340: "No usable Wi-Fi in car: use USB",                   # rhmiapp-91
         341: "Can't use WiFi Direct: set SSID name manually",     # rhmiapp-91 (NBT_WFD_SSID)
         342: "Car refused phone: turn on Bluetooth audio (Audio)",   # #480: the phone has no A2DP link to the car


         44: "CarPlay compatibility",   # 44 = CarPlay compatibility checkbox (rhmiapp-54-cpcompat)
         54: "Restart iDrive", 55: "Press again to restart iDrive", 56: "Restarting iDrive...",   # Settings: Restart iDrive row
         17: ABOUT}
# Per-language overrides (ASCII only, like the language names above).
LANG_TEXTS = {
    "de": {100011: "Stil der Medienkarte", 100012: "Medienkarte statt Karte (ohne Route)", 100013: "Minimal", 100014: "Quadratisches Cover", 100009: "Anzeige im Kombi", 100010: "Tag und Uhrzeit, wenn nichts spielt", 100004: "Kartenprofil im Kombiinstrument", 100005: "Aus", 100006: "Automatisch", 57: "iDrive-Radio in Android Auto anzeigen", 58: "Entertainment-Audio mit 48 kHz", 54: "iDrive neu starten", 55: "Erneut druecken: iDrive neu starten", 56: "iDrive startet neu...", 53: "Entertainment-Audioquelle deaktivieren", 52: "Navigationsansagen in die Musik mischen", 51: "Zwei-Finger-Geste auf Stumm schalten", 49: "Songtitel im Kombi", 340: "Kein nutzbares WLAN im Auto: USB verwenden", 341: "WLAN-Direct nicht nutzbar: SSID-Namen manuell setzen", 339: "Warte auf Bluetooth-Gerät", 335: "Warte auf Telefon über WLAN-Direct", 336: "Kein Bluetooth: Telefon im Auto löschen, neu koppeln", 337: "Telefon nicht im WLAN: im Auto löschen, neu koppeln", 338: "Auto lehnt Telefon ab: coding-requirements.md (GitHub)", 48: "Ansagen über das Radio (BT, Beta)", 22: "iDrive-Warnungen anzeigen", 21: "Navigation in Kombi/HUD anzeigen", 47: "Protokollierung aus (Leistungstest)", 45: "Version", 46: "Richtungen ohne Entfernungslimit", 20: "Fahrmodus-Wechsel anzeigen", 19: "MENU-Taste öffnet iDrive", 2: "Android Auto: Verbinden...", 18: "Protokolle auf USB speichern", 10: "Android Auto starten", 11: "Beenden erzwingen", 12: "Neu starten",
           13: "Verbinden...", 14: "Android Auto öffnen", 15: "Automatisch starten", 16: "Info", 23: "Einstellungen", 24: "Android Auto über USB", 25: "Telefon-GPS verwenden", 26: "WLAN-Direct-Netz verwenden (eigenes Passwort)", 27: "Natives Audio statt Bluetooth", 28: "Native Mediensteuerung wiederherstellen (Beta)", 29: "PF-Regeln installieren", 30: "PF-Regeln prüfen", 31: "PF-Regeln entfernen", 32: "Regeln werden geschrieben...", 33: "Regeln erfolgreich geschrieben", 34: "Regeln aktiv", 35: "Regeln werden geprüft...", 36: "Regeln vorhanden", 37: "Regeln vorhanden, nicht aktiv", 38: "Keine Regeln vorhanden", 39: "Regeln werden entfernt...", 40: "Regeln erfolgreich entfernt", 41: "Paketfilter aus, wie zuvor", 42: "Fertig, nicht aktiv - siehe Log", 43: "Fehlgeschlagen - siehe Log", 44: "CarPlay-Kompatibilität",
           17: "NBT-AAD: Native Android Auto Implementierung für NBT Evo.\\nEntwickelt von nanaisu.\\nMit Beiträgen von @houssems, @tom-pryor, @dn00, @sabifa,\\n@ryanriccio1, @pstryju, @owenashurst, @BobW5, @DreckSoft, @FreZZZeR, @LeongKY, @ryseek.\\ngithub.com/Sq00ky/Supra-iDrive6-Android-Auto\\nKostenlos. Falls du dafür bezahlt hast, wurdest du abgezockt."},
    "es-ES": { 100011: "Estilo de la tarjeta", 100012: "Tarjeta multimedia sin ruta", 100013: "Minimalista", 100014: "Portada cuadrada", 100009: "Panel del cuadro", 100010: "Día y hora sin música", 57: "Mostrar la radio de iDrive en Android Auto", 58: "Audio de entretenimiento a 48 kHz", 54: "Reiniciar iDrive", 55: "Pulse otra vez para reiniciar iDrive", 56: "Reiniciando iDrive...", 53: "Desactivar fuente de audio de entretenimiento", 52: "Indicaciones mezcladas con la música", 51: "Gesto de dos dedos: silenciar", 49: "Titulo de la cancion en el cuadro", 340: "Sin Wi-Fi utilizable en el coche: use USB", 341: "Wi-Fi Direct no disponible: fije el SSID a mano", 339: "Esperando dispositivo Bluetooth", 335: "Esperando el telefono por Wi-Fi Direct", 336: "Sin Bluetooth: borre el telefono del coche y emparejelo", 337: "Telefono sin Wi-Fi: borrelo del coche y emparejelo", 338: "El coche rechaza el telefono: coding-requirements.md (GitHub)", 48: "Avisos por la radio (BT, beta)", 22: "Mostrar avisos de iDrive", 21: "Mostrar navegacion en cuadro/HUD", 47: "Desactivar registro (prueba de rendimiento)", 45: "Version", 46: "Indicaciones a cualquier distancia", 20: "Mostrar cambios de modo de conduccion", 19: "La tecla MENU abre iDrive", 2: "Android Auto: Conectando...", 18: "Guardar registros en USB", 10: "Iniciar Android Auto", 11: "Forzar cierre", 12: "Reiniciar",
              13: "Conectando...", 14: "Abrir Android Auto", 15: "Iniciar automaticamente", 16: "Acerca de", 23: "Ajustes", 24: "Android Auto por USB", 25: "Usar el GPS del telefono", 26: "Usar la red Wi-Fi Direct (contrasena propia)", 27: "Usar audio nativo en lugar de Bluetooth", 28: "Restaurar controles multimedia nativos (beta)", 29: "Instalar reglas PF", 30: "Comprobar reglas PF", 31: "Desinstalar reglas PF", 32: "Escribiendo reglas...", 33: "Reglas escritas correctamente", 34: "Reglas activas", 35: "Comprobando reglas...", 36: "Reglas instaladas", 37: "Reglas instaladas, no activas", 38: "Reglas no instaladas", 39: "Eliminando reglas...", 40: "Reglas eliminadas correctamente", 41: "Filtro desactivado, como antes", 42: "Hecho, no activo - ver registro", 43: "Error - ver registro", 44: "Compatibilidad con CarPlay"},
    "fr-FR": { 100011: "Style de la carte média", 100012: "Carte média sans itinéraire", 100013: "Minimal", 100014: "Pochette carrée", 100009: "Panneau du combiné", 100010: "Jour et heure sans musique", 57: "Afficher la radio iDrive dans Android Auto", 58: "Audio divertissement à 48 kHz", 54: "Redemarrer iDrive", 55: "Appuyez encore pour redemarrer iDrive", 56: "Redemarrage d'iDrive...", 53: "Désactiver la source audio divertissement", 52: "Instructions mixées dans la musique", 51: "Geste à deux doigts : couper le son", 49: "Titre du morceau au combine", 340: "Aucun Wi-Fi utilisable : utilisez l'USB", 341: "Wi-Fi Direct inutilisable : definissez le SSID", 339: "En attente d'un appareil Bluetooth", 335: "En attente du telephone sur Wi-Fi Direct", 336: "Pas de Bluetooth : supprimez le telephone, rejumelez", 337: "Telephone hors Wi-Fi : supprimez-le de la voiture, rejumelez", 338: "La voiture refuse le telephone : coding-requirements.md (GitHub)", 48: "Annonces via la radio (BT, beta)", 22: "Afficher les avertissements iDrive", 21: "Afficher la navigation combine/HUD", 47: "Desactiver les journaux (test de performance)", 45: "Version", 46: "Directions a toute distance", 20: "Afficher les changements de mode de conduite", 19: "La touche MENU ouvre iDrive", 2: "Android Auto : Connexion...", 18: "Enregistrer les journaux sur USB", 10: "Demarrer Android Auto", 11: "Forcer l'arret", 12: "Redemarrer",
              13: "Connexion...", 14: "Ouvrir Android Auto", 15: "Demarrage automatique", 16: "A propos", 23: "Parametres", 24: "Android Auto par USB", 25: "Utiliser le GPS du telephone", 26: "Utiliser le reseau Wi-Fi Direct (mot de passe propre)", 27: "Utiliser l'audio natif au lieu du Bluetooth", 28: "Restaurer les commandes multimedia natives (beta)", 29: "Installer les regles PF", 30: "Verifier les regles PF", 31: "Desinstaller les regles PF", 32: "Ecriture des regles...", 33: "Regles ecrites avec succes", 34: "Regles actives", 35: "Verification des regles...", 36: "Regles en place", 37: "Regles en place, non actives", 38: "Regles absentes", 39: "Suppression des regles...", 40: "Regles supprimees avec succes", 41: "Filtre desactive, comme avant", 42: "Fait, non actif - voir journal", 43: "Echec - voir journal", 44: "Compatibilite CarPlay"},
    "it": { 100011: "Stile della scheda media", 100012: "Scheda media senza percorso", 100013: "Minimale", 100014: "Copertina quadrata", 100009: "Pannello del quadro", 100010: "Giorno e ora senza musica", 57: "Mostra la radio di iDrive in Android Auto", 58: "Audio intrattenimento a 48 kHz", 54: "Riavvia iDrive", 55: "Premi di nuovo per riavviare iDrive", 56: "Riavvio di iDrive...", 53: "Disattiva sorgente audio intrattenimento", 52: "Indicazioni mixate nella musica", 51: "Gesto a due dita: silenzia", 49: "Titolo del brano nel quadro", 340: "Nessun Wi-Fi utilizzabile in auto: usa USB", 341: "Wi-Fi Direct non usabile: imposta SSID a mano", 339: "In attesa del dispositivo Bluetooth", 335: "In attesa del telefono su Wi-Fi Direct", 336: "Nessun Bluetooth: elimina il telefono dall'auto e riabbina", 337: "Telefono non in Wi-Fi: eliminalo dall'auto e riabbina", 338: "L'auto rifiuta il telefono: coding-requirements.md (GitHub)", 48: "Annunci via radio (BT, beta)", 22: "Mostra gli avvisi di iDrive", 21: "Mostra navigazione in quadro/HUD", 47: "Disattiva log (test prestazioni)", 45: "Versione", 46: "Indicazioni a qualsiasi distanza", 20: "Mostra i cambi di modalita di guida", 19: "Il tasto MENU apre iDrive", 2: "Android Auto: Connessione...", 18: "Salva i log su USB", 10: "Avvia Android Auto", 11: "Arresto forzato", 12: "Riavvia",
           13: "Connessione...", 14: "Apri Android Auto", 15: "Avvio automatico", 16: "Informazioni", 23: "Impostazioni", 24: "Android Auto via USB", 25: "Usa il GPS del telefono", 26: "Usa la rete Wi-Fi Direct (password propria)", 27: "Usa l'audio nativo invece del Bluetooth", 28: "Ripristina comandi multimediali nativi (beta)", 29: "Installa regole PF", 30: "Verifica regole PF", 31: "Disinstalla regole PF", 32: "Scrittura regole...", 33: "Regole scritte correttamente", 34: "Regole attive", 35: "Verifica regole...", 36: "Regole presenti", 37: "Regole presenti, non attive", 38: "Regole assenti", 39: "Rimozione regole...", 40: "Regole rimosse correttamente", 41: "Filtro disattivato, come prima", 42: "Fatto, non attivo - vedi log", 43: "Errore - vedi log", 44: "Compatibilita CarPlay"},
    "pt": { 100011: "Estilo do cartão", 100012: "Cartão de mídia sem rota", 100013: "Minimalista", 100014: "Capa quadrada", 100009: "Painel do quadrante", 100010: "Dia e hora sem música", 57: "Mostrar o rádio do iDrive no Android Auto", 58: "Áudio de entretenimento a 48 kHz", 54: "Reiniciar o iDrive", 55: "Prima outra vez para reiniciar o iDrive", 56: "A reiniciar o iDrive...", 53: "Desativar fonte de áudio de entretenimento", 52: "Instruções de navegação misturadas na música", 51: "Gesto de dois dedos: silenciar", 49: "Titulo da musica no painel", 340: "Sem Wi-Fi utilizavel no carro: use USB", 341: "Wi-Fi Direct indisponivel: defina o SSID", 339: "A aguardar dispositivo Bluetooth", 335: "A aguardar o telefone por Wi-Fi Direct", 336: "Sem Bluetooth: apague o telefone no carro e emparelhe", 337: "Telefone sem Wi-Fi: apague-o no carro e emparelhe", 338: "O carro recusa o telefone: coding-requirements.md (GitHub)", 48: "Avisos pela radio (BT, beta)", 22: "Mostrar avisos do iDrive", 21: "Mostrar navegacao no painel/HUD", 47: "Desativar registo (teste de desempenho)", 45: "Versao", 46: "Indicacoes a qualquer distancia", 20: "Mostrar mudancas de modo de conducao", 19: "A tecla MENU abre o iDrive", 2: "Android Auto: A ligar...", 18: "Guardar registos em USB", 10: "Iniciar Android Auto", 11: "Forcar paragem", 12: "Reiniciar",
           13: "A ligar...", 14: "Abrir Android Auto", 15: "Iniciar automaticamente", 16: "Sobre", 23: "Definicoes", 24: "Android Auto por USB", 25: "Usar o GPS do telefone", 26: "Usar a rede Wi-Fi Direct (palavra-passe propria)", 27: "Usar audio nativo em vez de Bluetooth", 28: "Restaurar controlos multimedia nativos (beta)", 29: "Instalar regras PF", 30: "Verificar regras PF", 31: "Desinstalar regras PF", 32: "A escrever regras...", 33: "Regras escritas com sucesso", 34: "Regras ativas", 35: "A verificar regras...", 36: "Regras instaladas", 37: "Regras instaladas, nao ativas", 38: "Regras nao instaladas", 39: "A remover regras...", 40: "Regras removidas com sucesso", 41: "Filtro desligado, como antes", 42: "Feito, nao ativo - ver registo", 43: "Falhou - ver registo", 44: "Compatibilidade CarPlay"},
    "pl": { 100011: "Styl karty multimediów", 100012: "Karta multimediów bez trasy", 100013: "Minimalny", 100014: "Kwadratowa okładka", 100009: "Panel w zegarach", 100010: "Dzień i godzina bez muzyki", 57: "Pokaż radio iDrive w Android Auto", 58: "Dźwięk Rozrywka w 48 kHz", 54: "Uruchom ponownie iDrive", 55: "Naciśnij ponownie, aby uruchomić iDrive", 56: "Ponowne uruchamianie iDrive...", 321: "Łączenie z telefonem...", 322: "Połączono", 323: "Czekam na telefon", 324: "Android Auto: brak Wi-Fi Direct, użyj USB", 325: "Android Auto: brak sieci CarPlay, używam Wi-Fi Direct", 326: "Czekam na telefon w sieci CarPlay Wi-Fi", 327: "Brak CarPlay: włącz Wi-Fi Direct", 328: "Brak CarPlay i Wi-Fi Direct: użyj USB", 329: "Połączono przez Wi-Fi", 330: "Połączono przez USB", 331: "Łączenie z telefonem...", 332: "Czekam na telefon przez USB", 333: "Czekam: CarPlay Wi-Fi", 334: "Brak CarPlay: włącz Wi-Fi Direct", 400: "Profile HUD", 404: "Toyota Supra (J29)", 405: "Seria F (6WA)", 406: "6WB (brak sterownika)", 407: "Rozszerzony zestaw znaków w HUD", 408: "Seria F (6WA-F15)", 409: "Seria F (6WA-F30)", 53: "Wyłącz źródło dźwięku Rozrywka", 52: "Komunikaty nawigacji miksowane z muzyką", 51: "Gest dwoma palcami: wycisz", 49: "Tytuł utworu na zegarach", 340: "Wi-Fi w aucie niedostępne. Użyj USB", 341: "Wi-Fi Direct niedostępne. Ustaw SSID ręcznie", 339: "Czekam na urządzenie Bluetooth", 335: "Czekam na telefon przez Wi-Fi Direct", 336: "Brak Bluetooth: usuń telefon w aucie i sparuj ponownie", 337: "Telefon poza siecią Wi-Fi. Usuń go w iDrive i sparuj ponownie", 338: "Auto odrzuca telefon: coding-requirements.md (GitHub)", 48: "Komunikaty głosowe przez radio (BT, beta)", 22: "Pokazuj ostrzeżenia iDrive", 21: "Pokazuj nawigację na zegarach/HUD", 47: "Wyłącz zapis logów (test wydajności)", 45: "Wersja", 46: "Pokazuj wskazówki niezależnie od odległości", 20: "Pokazuj zmiany trybu jazdy", 19: "Przycisk MENU otwiera iDrive", 2: "Android Auto: Łączenie...", 18: "Zapisuj logi na USB", 10: "Uruchom Android Auto", 11: "Wymuś zatrzymanie", 12: "Uruchom ponownie", 1: "Android Auto",
           13: "Łączenie...", 14: "Otwórz Android Auto", 15: "Uruchamiaj automatycznie", 16: "Informacje", 23: "Ustawienia", 24: "Android Auto przez USB", 25: "Używaj GPS telefonu", 26: "Używaj sieci Wi-Fi Direct (własne hasło)", 27: "Używaj natywnego audio zamiast Bluetooth", 28: "Przywróć natywne sterowanie multimediami (beta)", 29: "Zainstaluj reguły PF", 30: "Sprawdź reguły PF", 31: "Odinstaluj reguły PF", 32: "Zapisywanie reguł...", 33: "Reguły zapisane pomyślnie", 34: "Reguły aktywne", 35: "Sprawdzanie reguł...", 36: "Reguły zainstalowane", 37: "Reguły zainstalowane, ale nieaktywne", 38: "Brak zainstalowanych reguł", 39: "Usuwanie reguł...", 40: "Reguły usunięte pomyślnie", 41: "Filtr pakietów wyłączony, jak wcześniej", 42: "Gotowe, reguły nieaktywne - sprawdź log", 43: "Błąd - sprawdź log", 44: "Zgodność z CarPlay",
           17: "NBT-AAD: natywne, bezprzewodowe Android Auto dla NBT Evo.\\nAutor: nanaisu.\\nWspółtwórcy: @houssems, @tom-pryor, @dn00, @sabifa,\\n@ryanriccio1, @pstryju, @owenashurst, @BobW5, @DreckSoft, @FreZZZeR, @LeongKY, @ryseek.\\ngithub.com/Sq00ky/Supra-iDrive6-Android-Auto\\nBezpłatne. Jeśli za to zapłaciłeś, zostałeś oszukany."},
    "hu": {
        2: "Android Auto: Csatlakozás...",                          # Android Auto: Connecting...
        10: "Android Auto indítása",                                # Start Android Auto
        11: "Kényszerített leállítás",                              # Force Stop
        12: "Újraindítás",                                          # Restart
        13: "Csatlakozás...",                                       # Connecting...
        14: "Android Auto megnyitása",                              # Open Android Auto
        15: "Automatikus indítás",                                  # Start automatically
        16: "Névjegy",                                              # About
        17: "NBT-AAD: Natív Android Auto implementáció az NBT Evóhoz.\\nFejlesztette: nanaisu.\\nKözreműködők: @houssems, @tom-pryor, @dn00, @sabifa,\\n@ryanriccio1, @pstryju, @owenashurst, @BobW5, @DreckSoft, @FreZZZeR, @LeongKY, @ryseek.\\ngithub.com/Sq00ky/Supra-iDrive6-Android-Auto\\nIngyenes. Ha fizettél érte, átvertek.",
        18: "Naplók mentése USB-re",                                # Save logs to USB
        19: "A MENU gomb az iDrive-ra visz",                        # MENU key opens iDrive
        20: "Menetmód-váltás megjelenítése",                        # Show driving mode changes
        21: "Navigáció megjelenítése a műszerfalon/HUD-on",         # Show navigation in HUD/gauge cluster
        22: "iDrive-figyelmeztetések megjelenítése",                # Show iDrive warnings
        23: "Beállítások",                                          # Settings
        24: "Android Auto USB-kapcsolaton",                         # Android Auto over USB
        25: "Telefon GPS használata",                               # Use Phone GPS
        26: "WiFi Direct hálózat használata (saját jelszóval)",     # Use WiFi Direct Network (own password)
        27: "Natív hang Bluetooth helyett",                         # Use Native Audio instead of Bluetooth
        28: "Natív médiavezérlés visszaállítása (béta)",            # Native Functionality Media Controls Restore (beta)
        29: "Tűzfal-szabályok telepítése",                          # Install PF Rules
        30: "Tűzfal-szabályok ellenőrzése",                         # Check PF Rules
        31: "Tűzfal-szabályok eltávolítása",                        # Uninstall PF Rules
        32: "Szabályok írása...",                                   # Writing rules...
        33: "Szabályok sikeresen kiírva",                           # Rules successfully written
        34: "Szabályok aktívak",                                    # Rules active
        35: "Szabályok ellenőrzése...",                             # Checking rules...
        36: "Szabályok jelen vannak",                               # Rules in place
        37: "Szabályok jelen vannak, de nem aktívak",               # Rules in place, not active
        38: "Nincsenek szabályok",                                  # Rules not in place
        39: "Szabályok eltávolítása...",                            # Removing rules...
        40: "Szabályok sikeresen eltávolítva",                      # Rules successfully removed
        41: "Csomagszűrő kikapcsolva, mint korábban",               # Packet filter off, as before
        42: "Kész, nem aktív - lásd a logot",                       # Done, not active - see log
        43: "Sikertelen - lásd a LOG-ot",                           # Failed - see log
        44: "CarPlay-kompatibilitás",                               # CarPlay compatibility
        45: "Verzió",                                               # Version
        46: "Navigációs utasítások távolságtól függetlenül",        # Show directions at any distance
        47: "Naplózás kikapcsolása (teljesítményteszt)",            # Disable logging (performance test)
        48: "Navigációs hangok a rádión (BT, béta)",                # Prompts on car radio (BT, beta)
        49: "Zeneszám címe a műszerfalon",                          # Song title in gauge cluster
        51: "Kétujjas mozdulat (Gesture) némítás",                  # Switch 2 Finger Gesture to Mute
        52: "Navigációs hangok a zenébe keverve",                   # Nav prompts mixed into Music
        53: "Média hangforrás kikapcsolása",                        # Disable Entertainment audio source
        54: "iDrive újraindítása",                                  # Restart iDrive
        55: "Nyomd meg újra az iDrive újraindításához",             # Press again to restart iDrive
        56: "iDrive újraindítása...",                               # Restarting iDrive...
        57: "iDrive-rádió megjelenítése az Android Autóban",        # Show iDrive radio in Android Auto
        58: "Média hang 48 kHz-en",                                 # Entertainment audio at 48 kHz
        # 320-342: állapotsorok (belépő sor és Start sor)
        320: "Android Auto",                                        # Android Auto
        321: "Csatlakozás a telefonhoz...",                         # Connecting to the phone...
        322: "Csatlakoztatva",                                      # Connected
        323: "Várakozás a telefonra",                               # Waiting for the phone
        324: "Android Auto: nincs Wi-Fi Direct, használj USB csatlakozást",  # Android Auto: no Wi-Fi Direct, use USB
        325: "Android Auto: nincs CarPlay-hálózat, Wi-Fi Direct használata",  # Android Auto: no CarPlay network, using Wi-Fi Direct
        326: "Várakozás a telefonra CarPlay Wi-Fi-n",               # Waiting for phone on CarPlay Wi-Fi
        327: "Nincs CarPlay: kapcsold be a WiFi Directet",          # No CarPlay: enable WiFi Direct
        328: "Nincs CarPlay és WiFi Direct: használj USB csatlakozást",  # No CarPlay or WiFi Direct: use USB
        329: "Csatlakoztatva Wi-Fi-n",                              # Connected over Wi-Fi
        330: "Csatlakoztatva USB-n",                                # Connected over USB
        331: "Csatlakozás a telefonhoz...",                         # Connecting to the phone...
        332: "Várakozás a telefonra USB-n",                         # Waiting for phone over USB
        333: "Várakozás: CarPlay Wi-Fi",                            # Waiting: CarPlay Wi-Fi
        334: "Nincs CarPlay: kapcsold be a WiFi Directet",          # No CarPlay: enable WiFi Direct
        335: "Várakozás a telefonra Wi-Fi Directen",                # Waiting for phone on Wi-Fi Direct
        336: "Nincs Bluetooth: töröld a telefont az autóban, párosítsd újra",  # No Bluetooth link: forget phone in car, pair again
        337: "Telefon nincs Wi-Fi-n: töröld az autóban, párosítsd újra",  # Phone not on Wi-Fi: forget phone in car, pair again
        338: "Az autó elutasítja a telefont: lásd coding-requirements.md (GitHub)",  # Car refused phone: see coding-requirements.md (GitHub)
        339: "Várakozás Bluetooth-eszközre",                        # Waiting for Bluetooth device
        340: "Nincs használható Wi-Fi az autóban: használj USB csatlakozást",  # No usable Wi-Fi in car: use USB
        341: "WiFi Direct nem használható: add meg az SSID-t",      # Can't use WiFi Direct: set SSID name manually
        342: "Az autó elutasítja a telefont: kapcsold be a Bluetooth-hangot (Audio)",  # Car refused phone: turn on Bluetooth audio (Audio)
        # 400-409: HUD profilok (sor, oldalcím, választások) és a 6WA HUD bővített karakterkészlet
        400: "HUD profilok",                                        # HUD profiles
        404: "Toyota Supra (J29)",                                  # Toyota Supra (J29)
        405: "F-széria (6WA)",                                      # F-series (6WA)
        406: "6WB (még nem támogatott)",                            # 6WB (no driver yet)
        407: "Bővített karakterkészlet a HUD-on",                   # Extended character set in HUD
        408: "F-széria (6WA-F15)",                                  # F-Series (6WA-F15)
        409: "F-széria (6WA-F30)",                                  # F-Series (6WA-F30)
        # 100001-100054: Beállítások almenük (kapcsolat, hang, kijelző, műszerfal/HUD, diagnosztika)
        100001: "Rolls-Royce IC High HUD",                          # Rolls-Royce IC High HUD
        100002: "BMW F-széria 6WB HUD",                             # BMW F-series 6WB HUD
        100003: "BMW F-széria 6WB HUD (NBT elrendezés)",            # BMW F-series 6WB HUD (NBT layout)
        100004: "Térképprofil a műszerfalon",                       # Cluster map profile
        100005: "Ki",                                               # Off
        100006: "Automatikus",                                      # Automatic
        100007: "Toyota Supra (J29)",                               # Toyota Supra (J29)
        100008: "BMW G30",                                          # BMW G30
        100009: "Műszerfal panel",                                  # Cluster panel
        100010: "Nap és idő, ha nincs zene",                        # Day and time when no song plays
        100011: "Médiakártya stílusa",                              # Media card style
        100012: "Médiakártya a térkép helyett (térképprofil kell)", # Media card instead of map (needs Cluster map profile)
        100013: "Minimális",                                        # Minimal
        100014: "Négyzetes borító",                                 # Square art
        100015: "Kapcsolat",                                        # Connection
        100016: "Hang",                                             # Audio
        100017: "Kijelző és kezelés",                               # Screen & controls
        100018: "Műszerfal és HUD",                                 # Cluster & HUD
        100019: "Diagnosztika",                                     # Diagnostics
        100020: "Navigációs utasítások",                            # Show directions
        100021: "Mint az iDrive navigáció (alapértelmezett)",       # Like iDrive navigation (default)
        100022: "Röviddel a kanyar előtt",                          # Shortly before the turn
        100023: "Az utolsó mérföldön",                              # In the last mile
        100024: "Bármilyen távolságnál",                            # At any distance
        100025: "Képpontsűrűség (DPI)",                             # Display density (DPI)
        100026: "+10 DPI",                                          # +10 DPI
        100027: "-10 DPI",                                          # -10 DPI
        100028: "+1 DPI",                                           # +1 DPI
        100029: "-1 DPI",                                           # -1 DPI
        100030: "Alapértelmezett visszaállítása",                   # Reset to default
        100031: "Érték megadása",                                   # Type a value
        100032: "+5 DPI",                                           # +5 DPI
        100033: "-5 DPI",                                           # -5 DPI
        100034: "Controller gombjai",                               # Controller buttons
        100035: "Alap kiosztás",                                    # Standard layout
        100036: "ID4 kiosztás",                                     # ID4 layout
        100037: "Hívás",                                            # Call
        100038: "Média",                                            # Media
        100039: "Navigáció",                                        # Navigation
        100040: "Lejátszás / szünet",                               # Play / Pause
        100041: "Következő szám",                                   # Next track
        100042: "Előző szám",                                       # Previous track
        100043: "Hangasszisztens",                                  # Voice assistant
        100044: "Csak iDrive, nem Android Auto",                    # iDrive only, not Android Auto
        100045: "Nyomd meg a Controller azon gombját, amelyet erre szeretnél.\\nMegjegyzés: az iDrive előbb a gomb saját képernyőjét nyitja meg, utána visszajön ez a menü.\\nBACK vagy MENU: mégse",  # Press the controller button you want for this.\nNote: iDr...
        100046: "Mentve.\\nBACK: vissza a listához",                # Saved.\nBACK: back to the list
        100047: "Hőmérsékletek a térkép helyett",                   # Temperatures instead of map
        100048: "Hőmérséklet Fahrenheitben",                        # Temperatures in Fahrenheit
        100049: "Médiakártya a navigáció előtt",                    # Media card before navigation
        100054: "BMW G-széria",                                     # BMW G-series
    },
         "tr": { 100011: "Medya kartı stili", 100012: "Rota yokken medya kartı", 100013: "Minimal", 100014: "Kare kapak", 100009: "Gösterge paneli", 100010: "Müzik yokken gün ve saat", 57: "iDrive radyosunu Android Auto'da göster", 58: "Eglence sesi 48 kHz", 54: "iDrive'i Yeniden Baslat", 55: "iDrive'i yeniden baslatmak icin tekrar basin", 56: "iDrive yeniden baslatiliyor...", 53: "Eglence ses kaynagini devre disi birak", 52: "Navigasyon sesleri Muzige karistirilsin", 51: "Iki Parmak Hareketini Sessize Almaya Cevir", 49: "Gosterge panelinde sarki adi", 340: "Aracta kullanilabilir Wi-Fi yok: USB kullanin", 341: "WiFi Direct kullanilamiyor: SSID adini manuel ayarlayin", 339: "Bluetooth aygitti bekleniyor", 335: "Wi-Fi Direct uzerinde telefon bekleniyor", 336: "Bluetooth baglantisi yok: telefonu aractan silin, tekrar eslestirin", 337: "Telefon Wi-Fi'de degil: aractan silin, tekrar eslestirin", 338: "Arac telefonu reddetti: coding-requirements.md (GitHub)", 48: "Arac radiosunda sesli uyarilar (BT, beta)", 22: "iDrive uyarilarini goster", 21: "Navigasyonu gosterge/HUD'da goster", 47: "Gunluk kaydini devre disi birak (performans testi)", 45: "Surum", 46: "Her mesafede yonlendirmeleri goster", 20: "Surus modu degisikliklerini goster", 19: "MENU tusu iDrive'i acar", 2: "Android Auto: Baglaniyor...", 18: "Gunlukleri USB'ye kaydet", 10: "Android Auto'yu Baslat", 11: "Zorla Durdur", 12: "Yeniden Baslat", 1: "Android Auto",
          13: "Baglaniyor...", 14: "Android Auto'yu Ac", 15: "Otomatik baslat", 16: "Hakkinda", 23: "Ayarlar", 24: "USB uzerinden Android Auto", 25: "Telefon GPS'ini kullan", 26: "WiFi Direct Agini kullan (kendi sifresi)", 27: "Bluetooth yerine Yerel Ses kullan", 28: "Yerel Medya Kontrollerini Geri Yukle (beta)", 29: "PF Kurallarini Yukle", 30: "PF Kurallarini Kontrol Et", 31: "PF Kurallarini Kaldir", 32: "Kurallar yaziliyor...", 33: "Kurallar basariyla yazildi", 34: "Kurallar aktif", 35: "Kurallar kontrol ediliyor...", 36: "Kurallar mevcut", 37: "Kurallar mevcut, aktif degil", 38: "Kurallar mevcut degil", 39: "Kurallar kaldiriliyor...", 40: "Kurallar basariyla kaldirildi", 41: "Paket filtresi kapali, eskisi gibi", 42: "Tamamlandi, aktif degil - gunluge bakin", 43: "Basarisiz - gunluge bakin", 44: "CarPlay uyumlulugu", 320: "Android Auto", 321: "Telefona baglaniliyor...", 322: "Baglandi", 323: "Telefon bekleniyor", 324: "Android Auto: Wi-Fi Direct yok, USB kullanin", 325: "Android Auto: CarPlay agi yok, Wi-Fi Direct kullaniliyor", 326: "CarPlay Wi-Fi uzerinde telefon bekleniyor", 327: "CarPlay yok: WiFi Direct'i etkinlestirin", 328: "CarPlay veya WiFi Direct yok: USB kullanin", 329: "Wi-Fi uzerinden baglandi", 330: "USB uzerinden baglandi", 331: "Telefona baglaniliyor...", 332: "USB uzerinden telefon bekleniyor", 333: "Bekleniyor: CarPlay Wi-Fi", 334: "CarPlay yok: WiFi Direct'i etkinlestirin", 400: "HUD profilleri", 404: "Toyota Supra (J29)", 405: "F serisi (6WA)", 406: "6WB (henuz surucu yok)", 407: "HUD'da Kiril sokak isimleri",
          17: "NBT-AAD: NBT Evo icin yerel kablosuz Android Auto.\\nGelistiren: nanaisu.\\nKatkida bulunanlar: @houssems, @tom-pryor, @dn00, @sabifa,\\n@ryanriccio1, @pstryju, @owenashurst, @BobW5, @DreckSoft, @FreZZZeR, @LeongKY, @ryseek.\\ngithub.com/Sq00ky/Supra-iDrive6-Android-Auto\\nUcretsizdir. Bunun icin para odediyseniz dolandirildiniz."},
    "ru": { 100011: "Стиль медиакарточки", 100012: "Медиакарточка без маршрута", 100013: "Минимальный", 100014: "Квадратная обложка", 100009: "Панель приборов", 100010: "День и время без музыки", 54: "Перезапустить iDrive", 55: "Нажмите ещё раз, чтобы перезапустить iDrive", 56: "Перезапуск iDrive...", 
        2: "Android Auto: подключение...",
        10: "Запустить Android Auto",
        11: "Принудительно остановить",
        12: "Перезапустить",
        13: "Подключение...",
        14: "Открыть Android Auto",
        15: "Запускать автоматически",
        16: "О программе",
        17: ("NBT-AAD: встроенная поддержка беспроводного Android Auto для NBT Evo.\\n"
             "Разработчик: nanaisu\\n"
             "Участники: @houssems, @tom-pryor, @dn00, @sabifa,\\n"
             "@ryanriccio1, @pstryju, @owenashurst, @BobW5, @DreckSoft, @FreZZZeR, @LeongKY, @ryseek\\n"
             "github.com/Sq00ky/Supra-iDrive6-Android-Auto\\n"
             "Программа бесплатная. Если вы за неё заплатили, вас обманули."),
        18: "Сохранять журналы на USB",
        19: "Кнопка MENU открывает iDrive",
        20: "Показывать смену режима движения",
        21: "Навигация на HUD и приборной панели",
        22: "Показывать предупреждения iDrive",
        23: "Настройки",
        24: "Android Auto через USB",
        25: "Использовать GPS телефона",
        26: "Wi-Fi Direct со своим паролем",
        27: "Штатный звук вместо Bluetooth",
        28: "Вернуть штатное управление медиа (бета)",
        29: "Установить правила PF",
        30: "Проверить правила PF",
        31: "Удалить правила PF",
        32: "Запись правил...",
        33: "Правила успешно записаны",
        34: "Правила действуют",
        35: "Проверка правил...",
        36: "Правила установлены",
        37: "Правила установлены, но не действуют",
        38: "Правила не установлены",
        39: "Удаление правил...",
        40: "Правила успешно удалены",
        41: "Пакетный фильтр остался выключен",
        42: "Правила не действуют. См. журнал",
        43: "Ошибка. См. журнал",
        44: "Совместимость с CarPlay",
        45: "Версия",
        46: "Подсказки на любом расстоянии",
        47: "Отключить журнал (тест быстродействия)",
        48: "Подсказки через магнитолу (BT, бета)",
        49: "Название трека на приборной панели",
        51: "Жест двумя пальцами отключает звук",
        52: "Подсказки навигации поверх музыки",
        53: "Отключить аудиоисточник «Мультимедиа»",
        57: "Показывать радио iDrive в Android Auto",
        58: "Аудио «Мультимедиа» 48 кГц",
        321: "Подключение к телефону...",
        322: "Подключено",
        323: "Ожидание телефона",
        324: "Нет Wi-Fi Direct. Подключите USB",
        325: "Нет сети CarPlay. Используется Wi-Fi Direct",
        326: "Ожидание телефона в сети CarPlay",
        327: "Нет CarPlay. Включите Wi-Fi Direct",
        328: "Нет CarPlay и Wi-Fi Direct. Подключите USB",
        329: "Подключено по Wi-Fi",
        330: "Подключено по USB",
        331: "Подключение к телефону...",
        332: "Ожидание телефона по USB",
        333: "Ожидание в сети CarPlay",
        334: "Нет CarPlay. Включите Wi-Fi Direct",
        335: "Ожидание телефона по Wi-Fi Direct",
        336: "Нет Bluetooth. Удалите телефон из iDrive и подключите заново",
        337: "Телефон вне сети Wi-Fi. Удалите его из iDrive и подключите заново",
        338: "Автомобиль отклонил подключение. См. coding-requirements.md на GitHub",
        339: "Ожидание устройства Bluetooth",
        340: "Нет доступной сети Wi-Fi. Подключите USB",
        341: "Wi-Fi Direct недоступен. Укажите SSID вручную",
        400: "Профили HUD",
        404: "Toyota Supra (J29)",
        405: "Серия F (6WA)",
        406: "6WB (пока не поддерживается)",
        407: "Расширенный набор символов HUD",
        408: "Серия F (6WA-F15)",
    }
}
# Settings submenus (rhmiapp-107): the five page rows / titles, and the media card box that names the cluster map
# profile it needs. ASCII only, like the overrides above. Order: de, es, fr, it, pt, ru, pl, hu, tr.
SUBMENU_TEXTS = {
    100015: ("Verbindung", "Conexion", "Connexion", "Connessione", "Ligacao", "Подключение", "Połączenie",
             "Kapcsolat", "Baglanti"),
    100016: ("Audio", "Audio", "Audio", "Audio", "Audio", "Звук", "Dźwięk", "Hang", "Ses"),
    100017: ("Display & Bedienung", "Pantalla y controles", "Ecran et commandes", "Schermo e comandi",
             "Ecra e controlos", "Экран и управление", "Ekran i sterowanie", "Kijelzo es vezerles",
             "Ekran ve kontroller"),
    100018: ("Kombi & HUD", "Cuadro y HUD", "Combine et HUD", "Quadro e HUD", "Quadrante e HUD", "Приборка и HUD",
             "Zegary i HUD", "Muszerfal es HUD", "Gosterge ve HUD"),
    100019: ("Diagnose", "Diagnostico", "Diagnostic", "Diagnostica", "Diagnostico", "Диагностика", "Diagnostyka",
             "Diagnosztika", "Teshis"),
}
SUBMENU_LANGS = ("de", "es-ES", "fr-FR", "it", "pt", "ru", "pl", "hu", "tr")
for _i, _lang in enumerate(SUBMENU_LANGS):
    for _id, _row in SUBMENU_TEXTS.items():
        LANG_TEXTS.setdefault(_lang, {})[_id] = _row[_i]
# Show directions page (state 27): the row / page title and its four choices (NBT_KOMBI_NAV_APPROACH idrive, time,
# distance, off). Same order and ASCII rule as SUBMENU_TEXTS.
NAV_APPROACH_TEXTS = {
    100020: ("Abbiegehinweise anzeigen", "Mostrar indicaciones", "Afficher les directions", "Mostra indicazioni",
             "Mostrar indicacoes", "Показ подсказок", "Pokazuj wskazówki", "Navigacios utasitasok",
             "Yonlendirmeleri goster"),
    100021: ("Wie iDrive-Navigation (Standard)", "Como navegacion iDrive (estandar)", "Comme la nav. iDrive (par defaut)",
             "Come navigazione iDrive (default)", "Como a navegacao iDrive (padrao)", "Как в навигации iDrive (по умолч.)",
             "Jak w nawigacji iDrive (domyślnie)", "Mint az iDrive navigacio (alap)", "iDrive navigasyonu gibi (varsayilan)"),
    100022: ("Kurz vor dem Abbiegen", "Poco antes del giro", "Peu avant le virage", "Poco prima della svolta",
             "Pouco antes da curva", "Незадолго до поворота", "Krótko przed skrętem", "Rovid idovel a kanyar elott",
             "Donusten kisa sure once"),
    100023: ("Auf der letzten Meile", "En la ultima milla", "Dans le dernier mile", "Nell'ultimo miglio",
             "Na ultima milha", "На последней миле", "Na ostatniej mili", "Az utolso merfoldon", "Son milde"),
    100024: ("Ohne Entfernungslimit", "A cualquier distancia", "A toute distance", "A qualsiasi distanza",
             "A qualquer distancia", "На любом расстоянии", "Niezależnie od odległości", "Tavolsagtol fuggetlenul",
             "Her mesafede"),
}
for _i, _lang in enumerate(SUBMENU_LANGS):
    for _id, _row in NAV_APPROACH_TEXTS.items():
        LANG_TEXTS[_lang][_id] = _row[_i]
# Display density page (state 28): its title and the reset row (the step rows are numbers). Same order as SUBMENU_TEXTS.
DPI_TEXTS = {
    100025: ("Anzeigedichte (DPI)", "Densidad de pantalla (DPI)", "Densite d'affichage (DPI)", "Densita schermo (DPI)",
             "Densidade de ecra (DPI)", "Плотность экрана (DPI)", "Gęstość ekranu (DPI)", "Kepernyo suruseg (DPI)",
             "Ekran yogunlugu (DPI)"),
    100030: ("Auf Standard zuruecksetzen", "Restablecer valor predeterminado", "Valeur par defaut", "Ripristina predefinito",
             "Repor predefinicao", "Сбросить по умолчанию", "Przywróć domyślne", "Alapertek visszaallitasa",
             "Varsayilana sifirla"),
    100031: ("Wert eingeben", "Introducir un valor", "Saisir une valeur", "Inserisci un valore", "Introduzir um valor",
             "Ввести значение", "Wpisz wartość", "Ertek megadasa", "Deger girin"),
}
for _i, _lang in enumerate(SUBMENU_LANGS):
    for _id, _row in DPI_TEXTS.items():
        LANG_TEXTS[_lang][_id] = _row[_i]
# Controller buttons page (state 30) and its press-a-button pages (31-38). Same order and ASCII rule as SUBMENU_TEXTS.
# "ID4" and the button names (BACK, MENU) stay as printed on the controller.
KEYS_TEXTS = {
    100034: ("Controller-Tasten", "Botones del controlador", "Touches du controleur", "Tasti del controller",
             "Botoes do comando", "Кнопки контроллера", "Przyciski kontrolera", "Kontroller gombjai", "Kumanda tuslari"),
    100035: ("Standardbelegung", "Distribucion estandar", "Disposition standard", "Disposizione standard",
             "Disposicao padrao", "Стандартная раскладка", "Układ standardowy", "Alap kiosztas", "Standart duzen"),
    100036: ("ID4-Belegung", "Distribucion ID4", "Disposition ID4", "Disposizione ID4", "Disposicao ID4",
             "Раскладка ID4", "Układ ID4", "ID4 kiosztas", "ID4 duzeni"),
    100037: ("Anruf", "Llamada", "Appel", "Chiamata", "Chamada", "Звонок", "Połączenie", "Hivas", "Arama"),
    100038: ("Medien", "Multimedia", "Media", "Media", "Midia", "Медиа", "Multimedia", "Media", "Medya"),
    100039: ("Navigation", "Navegacion", "Navigation", "Navigazione", "Navegacao", "Навигация", "Nawigacja",
             "Navigacio", "Navigasyon"),
    100040: ("Wiedergabe / Pause", "Reproducir / Pausa", "Lecture / Pause", "Riproduci / Pausa", "Reproduzir / Pausa",
             "Воспроизведение / пауза", "Odtwarzanie / pauza", "Lejatszas / Szunet", "Oynat / Duraklat"),
    100041: ("Naechster Titel", "Pista siguiente", "Piste suivante", "Brano successivo", "Faixa seguinte",
             "Следующий трек", "Następny utwór", "Kovetkezo szam", "Sonraki parca"),
    100042: ("Vorheriger Titel", "Pista anterior", "Piste precedente", "Brano precedente", "Faixa anterior",
             "Предыдущий трек", "Poprzedni utwór", "Elozo szam", "Onceki parca"),
    100043: ("Sprachassistent", "Asistente de voz", "Assistant vocal", "Assistente vocale", "Assistente de voz",
             "Голосовой ассистент", "Asystent głosowy", "Hangasszisztens", "Sesli asistan"),
    100044: ("Nur iDrive, nicht Android Auto", "Solo iDrive, no Android Auto", "iDrive seul, pas Android Auto",
             "Solo iDrive, non Android Auto", "So iDrive, nao Android Auto", "Только iDrive, не Android Auto",
             "Tylko iDrive, nie Android Auto", "Csak iDrive, nem Android Auto", "Sadece iDrive, Android Auto degil"),
    100045: ("Druecken Sie die gewuenschte Controller-Taste.\\nHinweis: iDrive oeffnet zuerst den Bildschirm dieser Taste, danach kommt dieses Menue zurueck.\\nBACK oder MENU: Abbrechen",
             "Pulse el boton del controlador que desee.\\nNota: iDrive abrira primero la pantalla de ese boton y luego volvera este menu.\\nBACK o MENU: cancelar",
             "Appuyez sur la touche du controleur souhaitee.\\nRemarque : iDrive ouvre d'abord l'ecran de cette touche, puis ce menu revient.\\nBACK ou MENU : annuler",
             "Premi il tasto del controller che vuoi usare.\\nNota: iDrive apre prima la schermata di quel tasto, poi torna questo menu.\\nBACK o MENU: annulla",
             "Prima o botao do comando que pretende.\\nNota: o iDrive abre primeiro o ecra desse botao e depois este menu volta.\\nBACK ou MENU: cancelar",
             "Нажмите нужную кнопку контроллера.\\nВнимание: iDrive сначала откроет экран этой кнопки, затем вернётся это меню.\\nBACK или MENU: отмена",
             "Naciśnij wybrany przycisk kontrolera.\\niDrive najpierw otworzy ekran przypisany do przycisku, a potem wróci do tego menu.\\nBACK lub MENU: anuluj",
             "Nyomja meg a kivant kontroller gombot.\\nMegjegyzes: az iDrive eloszor a gomb sajat kepernyojet nyitja meg, utana visszater ez a menu.\\nBACK vagy MENU: megse",
             "Istediginiz kumanda tusuna basin.\\nNot: iDrive once o tusun kendi ekranini acar, sonra bu menu geri gelir.\\nBACK veya MENU: iptal"),
    100046: ("Gespeichert.\\nBACK: zurueck zur Liste", "Guardado.\\nBACK: volver a la lista", "Enregistre.\\nBACK : retour a la liste",
             "Salvato.\\nBACK: torna all'elenco", "Guardado.\\nBACK: voltar a lista", "Сохранено.\\nBACK: назад к списку",
             "Zapisano.\\nBACK: powrót do listy", "Mentve.\\nBACK: vissza a listahoz", "Kaydedildi.\\nBACK: listeye don"),
}
for _i, _lang in enumerate(SUBMENU_LANGS):
    for _id, _row in KEYS_TEXTS.items():
        LANG_TEXTS[_lang][_id] = _row[_i]
TEMPS_TEXTS = {   # SUBMENU_LANGS order: de, es-ES, fr-FR, it, pt, ru, pl, hu, tr
    100047: ("Temperaturen statt Karte", "Temperaturas en lugar del mapa", "Temperatures au lieu de la carte",
             "Temperature al posto della mappa", "Temperaturas em vez do mapa", "Температуры вместо карты",
             "Temperatury zamiast mapy", "Homersekletek terkep helyett", "Harita yerine sicakliklar"),
    100048: ("Temperaturen in Fahrenheit", "Temperaturas en Fahrenheit", "Temperatures en Fahrenheit",
             "Temperature in Fahrenheit", "Temperaturas em Fahrenheit", "Температуры в Фаренгейтах",
             "Temperatury w °F", "Homerseklet Fahrenheitben", "Sicakliklar Fahrenheit olarak"),
    100049: ("Medienkarte vor Navigation", "Multimedia antes que navegacion", "Carte media avant la navigation",
             "Scheda media prima del navigatore", "Cartao de midia antes da navegacao", "Медиакарточка важнее навигации",
             "Karta multimediów przed nawigacją", "Mediakartya a navigacio elott", "Medya karti navigasyondan once"),
}
for _i, _lang in enumerate(SUBMENU_LANGS):
    for _id, _row in TEMPS_TEXTS.items():
        LANG_TEXTS[_lang][_id] = _row[_i]
# HUD profile BMW G-series (NBT_CLUSTER=g30, #472). Same order as SUBMENU_TEXTS; Hungarian keeps its accents like the
# other HUD profile names (405 / 408).
G_SERIES_TEXTS = {
    100054: ("BMW G-Serie", "BMW Serie G", "BMW Serie G", "BMW Serie G", "BMW Serie G", "BMW серия G", "BMW seria G",
             "BMW G-széria", "BMW G serisi"),
}
for _i, _lang in enumerate(SUBMENU_LANGS):
    for _id, _row in G_SERIES_TEXTS.items():
        LANG_TEXTS[_lang][_id] = _row[_i]
BT_AUTO_SOURCE_TEXTS = {
    "de": "Beim Verbinden von Android Auto automatisch zur Bluetooth-Audioquelle wechseln",
    "en-UK": "Automatically switch audio source to Bluetooth when Android Auto connects",
    "en-US": "Automatically switch audio source to Bluetooth when Android Auto connects",
    "es-ES": "Cambiar automáticamente la fuente de audio a Bluetooth al conectar Android Auto",
    "es-US": "Cambiar automáticamente la fuente de audio a Bluetooth al conectar Android Auto",
    "fr-FR": "Basculer automatiquement la source audio sur Bluetooth à la connexion d’Android Auto",
    "fr-CA": "Basculer automatiquement la source audio sur Bluetooth à la connexion d’Android Auto",
    "it": "Passa automaticamente alla sorgente audio Bluetooth quando Android Auto si connette",
    "pt": "Mudar automaticamente a fonte de áudio para Bluetooth ao ligar o Android Auto",
    "ru": "Автоматически переключать источник звука на Bluetooth при подключении Android Auto",
    "hu": "Az Android Auto csatlakozásakor automatikusan váltson Bluetooth-hangforrásra",
    "pl": "Automatycznie przełączaj źródło na Bluetooth po połączeniu Android Auto",
    "tr": "Android Auto bağlandığında ses kaynağını otomatik olarak Bluetooth'a geçir",
}

TEXTS[59] = BT_AUTO_SOURCE_TEXTS["en-UK"]
for lang in LANGS:
    LANG_TEXTS.setdefault(lang, {})[59] = BT_AUTO_SOURCE_TEXTS[lang]

MEDIA_CARD = {"de": "Medienkarte statt Karte (Kartenprofil im Kombi noetig)",
              "es-ES": "Tarjeta multimedia sin ruta (requiere perfil de mapa)",
              "fr-FR": "Carte media sans itineraire (profil de carte requis)",
              "it": "Scheda media senza percorso (serve un profilo mappa)",
              "pt": "Cartao de midia sem rota (requer perfil de mapa)",
              "ru": "Медиакарточка без маршрута (нужен профиль карты)",
              "pl": "Karta multimediów bez trasy (wymaga profilu mapy)",
              "hu": "Mediakartya utvonal nelkul (kartenprofil szukseges)",
              "tr": "Rota yokken medya karti (harita profili gerekir)"}
for _lang, _text in MEDIA_CARD.items():
    LANG_TEXTS[_lang][100012] = _text
LANG_TEXTS["pl"].update({
    342: "Auto odrzuciło połączenie. Włącz dźwięk Bluetooth w telefonie (Audio)",
    100001: "Rolls-Royce IC High HUD",
    100002: "BMW serii F – HUD 6WB",
    100003: "BMW serii F – HUD 6WB (układ NBT)",
    100004: "Profil mapy na zegarach",
    100005: "Wyłączony",
    100006: "Automatyczny",
})
# Manufacturer page, automatic choice and favourites visibility.
TEXTS.update({100050: "Car manufacturer", 100051: "Auto", 100052: "Disable Favorites Bar"})
for lang, labels in {
    "de": ("Fahrzeughersteller", "Automatisch", "Favoritenleiste ausblenden"),
    "es-ES": ("Fabricante del vehículo", "Automático", "Ocultar barra de favoritos"),
    "fr-FR": ("Constructeur automobile", "Automatique", "Masquer la barre des favoris"),
    "it": ("Costruttore del veicolo", "Automatico", "Nascondi barra dei preferiti"),
    "pt": ("Fabricante do veículo", "Automático", "Ocultar barra de favoritos"),
    "ru": ("Производитель автомобиля", "Автоматически", "Скрыть панель избранного"),
    "pl": ("Producent samochodu", "Automatycznie", "Wyłącz pasek ulubionych"),
    "hu": ("Autógyártó", "Automatikus", "Kedvencek sávjának elrejtése"),
    "tr": ("Araç üreticisi", "Otomatik", "Favoriler çubuğunu gizle"),
}.items():
    LANG_TEXTS[lang].update(dict(zip((100050, 100051, 100052), labels)))
LANG_TEXTS["es-US"] = LANG_TEXTS["es-ES"]
LANG_TEXTS["fr-CA"] = LANG_TEXTS["fr-FR"]
VOLUME_STYLE_TEXTS = {
    "en-UK": ("Volume bar style", "With labels (BMW style)", "Classic (AA style)"),
    "en-US": ("Volume bar style", "With labels (BMW style)", "Classic (AA style)"),
    "de": ("Stil der Lautstärkeanzeige", "Mit Beschriftung (BMW-Stil)", "Klassisch (AA-Stil)"),
    "es-ES": ("Estilo de la barra de volumen", "Con etiquetas (estilo BMW)", "Clásico (estilo AA)"),
    "es-US": ("Estilo de la barra de volumen", "Con etiquetas (estilo BMW)", "Clásico (estilo AA)"),
    "fr-FR": ("Style de la barre de volume", "Avec libellés (style BMW)", "Classique (style AA)"),
    "fr-CA": ("Style de la barre de volume", "Avec libellés (style BMW)", "Classique (style AA)"),
    "it": ("Stile della barra del volume", "Con etichette (stile BMW)", "Classico (stile AA)"),
    "pt": ("Estilo da barra de volume", "Com etiquetas (estilo BMW)", "Clássico (estilo AA)"),
    "ru": ("Стиль шкалы громкости", "С подписями (стиль BMW)", "Классический (стиль AA)"),
    "hu": ("Hangerősáv stílusa", "Felirattal (BMW-stílus)", "Klasszikus (AA-stílus)"),
    "pl": ("Styl paska głośności", "Z etykietami (Styl BMW)", "Klasyczny (Styl AA)"),
    "tr": ("Ses seviyesi çubuğunun stili", "Etiketli (BMW tarzı)", "Klasik (AA tarzı)"),
}

TEXTS.update(dict(zip((435, 436, 438), VOLUME_STYLE_TEXTS["en-UK"])))
for lang in LANGS:
    texts = LANG_TEXTS.setdefault(lang, {})
    texts.update(dict(zip((435, 436, 438), VOLUME_STYLE_TEXTS[lang])))

with zipfile.ZipFile(os.path.join(HERE, "NbtAad_ALL_Texts.zip"), "w", zipfile.ZIP_DEFLATED) as z:
    for lang, langname in LANGS.items():
        texts = dict(TEXTS)
        texts.update(LANG_TEXTS.get(lang, {}))
        body = "100000=%s\n" % langname + "".join("%d=%s\n" % (k, v) for k, v in sorted(texts.items()))
        z.writestr(lang + ".txt", body.encode("utf-8"))
icon = os.path.join(HERE, "..", "plugin", "res", "aa_row_icon_63x54.png")
preview = os.path.join(HERE, "..", "plugin", "res", "aa_content_preview_549x484.png")
with zipfile.ZipFile(os.path.join(HERE, "NbtAad_ALL_Images.zip"), "w", zipfile.ZIP_DEFLATED) as z:
    z.write(icon, "55001.png")                      # 63x54 row icon (imageIdModel 4)
    z.write(preview, "55002.png")                   # 549x484 content preview (imageIdModel 12, StatePreview 13)
    for f in range(8):                              # 55010..55017: entry-row "connecting" spinner frames (rhmiapp-6)
        z.write(os.path.join(HERE, "..", "plugin", "res", "spinner", "spin_%d.png" % f), "%d.png" % (55010 + f))
print("wrote NbtAad_ALL_Texts.zip, NbtAad_ALL_Images.zip")
