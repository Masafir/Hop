# Journal des versions

## 1.3.1 — 28 décembre 2026

- Icône au trait plus fin

## 1.3.0 — 28 décembre 2026

- Hop prévient quand une nouvelle version existe : un point apparaît sur la roue dentée, et le bouton « Installer » est
  dans Réglages > Général. Il demande le numéro de la dernière version à GitHub une fois par jour, sans rien envoyer sur
  vous ; cela se désactive dans les réglages ou le menu de l'icône

## 1.2.0 — 28 décembre 2026

- Recherche de mise à jour, dans Réglages > Général et dans le menu de l'icône. Hop demande la dernière version à GitHub,
  vérifie le fichier téléchargé, l'installe si vous le voulez, puis se rouvre. Rien n'est envoyé ni vérifié sans un clic
- Nouvelle icône

## 1.1.0 — 22 décembre 2026

- Fenêtre de réglages, séparée de la barre : favoris, disques, options. Elle s'ouvre par la roue dentée de la barre,
  `Ctrl+,`, le menu de l'icône ou « Réglages de Hop » dans le menu Démarrer
- Favoris : les ajouter, renommer, réordonner et retirer sans toucher à un fichier texte. Ils s'affichent dès
  l'ouverture de la barre ; l'étoile d'un résultat (`Ctrl+D`) l'ajoute ou le retire
- Les raccourcis personnels de la version 1.0.0 deviennent des favoris, sans rien refaire
- Choix des disques à parcourir et des dossiers à ignorer ; l'analyse en cours repart avec les nouveaux réglages

## 1.0.0 — 22 décembre 2026

Première version stable.

### Recherche
- Applications du menu Démarrer et du Microsoft Store, réglages Windows, commandes, fichiers du Bureau
- Programmes de tous les disques fixes, versions portables comprises, avec l'avancement affiché dans la barre
- Jeux Steam et Epic, et jeux reconnus par leurs raccourcis (Ubisoft, Riot, EA, GOG, Xbox) ; `jeux` les liste
- Accents facultatifs, fautes de frappe tolérées, initiales (`vscode`), calculs
- L'ordre s'adapte à ce qui est lancé le plus souvent
- Raccourcis personnels, créés et pointés par l'utilisateur

### Interface
- Verre neutre qui prend les couleurs de ce qu'il y a derrière, clair ou sombre selon le fond ; fond uni, au thème
  de Windows, si les effets de transparence sont désactivés ou en contraste élevé
- Disque et chemin sous chaque résultat, coupés au milieu quand ils sont trop longs
- Boutons sur chaque résultat pour ouvrir son emplacement (`Ctrl+Entrée`) ou l'exécuter en administrateur
  (`Ctrl+Maj+Entrée`)
- La ligne choisie ne bouge plus quand de nouveaux résultats arrivent pendant l'analyse
- « Effacer l'historique » dans le menu de l'icône

### Sécurité et vie privée
- Aucun accès réseau : seule la recherche web, sur demande, ouvre le navigateur
- Programmes Windows lancés par leur chemin complet, DLL liées cherchées dans System32 seulement
- Identifiants Steam et Epic vérifiés avant d'être placés dans une adresse
- Protections du compilateur : Control Flow Guard, pile matérielle (CET), contrôles `/sdl`
- Confirmation avant d'éteindre, de redémarrer, de fermer la session ou de vider la corbeille

### Performances
- Rendu logiciel : la barre n'occupe pas la mémoire de la carte graphique
- Analyse des disques à priorité minimale ; la liste précédente sert en attendant
