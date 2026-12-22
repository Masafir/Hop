<p align="center"><img src="assets/hop.png" width="112" alt=""></p>
<h1 align="center">Hop</h1>

<p align="center">Barre de recherche native pour Windows 11 : <code>Alt+Espace</code>, quelques lettres, <code>Entrée</code>.</p>

<p align="center">
  <a href="https://github.com/Masafir/Hop/releases/download/v1.0.0/Hop-1.0.0-Setup.exe"><img src="https://img.shields.io/badge/T%C3%A9l%C3%A9charger-Hop%201.0.0-2D68DC?style=for-the-badge&logo=windows11" alt="Télécharger Hop"></a>
</p>

<p align="center"><img src="assets/captures/corbeille.jpg" width="820" alt="« corbeile » tapé avec une faute : la corbeille sort en premier"></p>

L'installateur ne demande pas les droits administrateur. Il n'est pas signé : Windows peut afficher un
avertissement SmartScreen. Nouveautés : [CHANGELOG.md](CHANGELOG.md).

C++20, Win32, Direct2D/DirectWrite. Pas de .NET, pas d'Electron, pas d'accès réseau
(sauf si tu choisis « Chercher sur le web », qui ouvre ton navigateur).

## En images

Le verre n'a pas de couleur à lui : il prend celles du fond, et passe en clair ou en sombre tout seul.

| | |
|---|---|
| ![Boutons dossier et administrateur](assets/captures/emplacement.jpg)<br>**Ouvrir l'emplacement ou exécuter en administrateur** | ![Calcul](assets/captures/calcul.jpg)<br>**Calculer, `Entrée` copie le résultat** |
| ![Paramètres Windows](assets/captures/parametres.jpg)<br>**Aller droit au bon paramètre Windows** | ![Verre clair](assets/captures/clair.jpg)<br>**Verre clair sur fond clair** |

## Ce qu'elle trouve

- **Applications** du menu Démarrer et du Microsoft Store
- **Programmes de tout le PC** : les `.exe` de tous les disques fixes, versions portables comprises
- **Jeux** Steam et Epic installés, plus ceux reconnus par leurs raccourcis (Ubisoft, Riot, EA, GOG, dossiers `Games`)
- **Commandes** : corbeille, vider la corbeille, veille, éteindre, redémarrer, verrouiller, dossiers courants
- **Paramètres Windows** : son, affichage, Bluetooth, mises à jour…
- **Bureau** : fichiers, et raccourcis rangés dans ses sous-dossiers
- **Calculs** : `12*3,5`, `2^10` ; `Entrée` copie le résultat

Les accents sont facultatifs, les petites fautes tolérées (`corbeile`), les initiales comprises
(`vscode` pour Visual Studio Code). Ce que tu lances souvent remonte. `jeux` liste tous les jeux,
les derniers joués en premier.

## Touches

| Touche | Effet |
|---|---|
| `Alt+Espace` | ouvrir / fermer (`Ctrl+Maj+Espace` si déjà pris) |
| `↑` `↓` `Tab` molette | choisir |
| `Entrée` ou clic | lancer |
| `Ctrl+Entrée` ou bouton dossier | ouvrir l'emplacement dans l'Explorateur |
| `Ctrl+Maj+Entrée` ou bouton bouclier | exécuter en administrateur (`.exe`, `.bat`, `.cmd`) |
| `Échap` | fermer |

Le raccourci est ignoré pendant un jeu en plein écran exclusif.

Clic droit sur l'icône près de l'horloge : raccourcis, historique, actualiser, lancer avec Windows, quitter.

## Raccourcis personnels

Hop n'en contient aucun au départ. « Ajouter un raccourci… » permet de choisir un fichier ;
« Modifier mes raccourcis » ouvre la liste, une ligne par raccourci :

```
notes = %USERPROFILE%\Documents\notes.txt
calc = Calculatrice
jeu: Mon jeu = C:\Dossier\MonJeu.exe
```

La cible est un programme, un fichier, un dossier, un lien, ou le nom d'un élément déjà trouvé.
Un raccourci remplace l'élément détecté qui porte le même nom. Après une modification à la main,
choisir « Actualiser l'index ».

## Parcours des disques

À chaque démarrage, Hop parcourt les disques fixes en tâche de fond, à priorité minimale. La barre
affiche l'avancement et reste utilisable ; la liste du démarrage précédent sert en attendant. Les dossiers
système et techniques (Windows, `node_modules`, fichiers temporaires…) sont ignorés, tout comme les clés USB et les lecteurs réseau. « Actualiser l'index » relance le parcours.

## Données

Dans `%LOCALAPPDATA%\Hop`, rien ne quitte le PC :

- `usage.tsv` : historique des lancements et des recherches qui y ont mené (« Effacer l'historique » le supprime)
- `raccourcis.txt` : tes raccourcis personnels
- `programmes.txt` : liste des programmes trouvés sur les disques

Pour accorder le verre au fond, Hop relève à l'ouverture la couleur moyenne de l'écran sous la barre (16 × 12 cases,
en mémoire seulement, jamais enregistrées).

## Compiler

```powershell
.\build.ps1
```

Résultat : `dist\Hop.exe`. Installateur et zip portable : `.\packaging\build-release.ps1` (Inno Setup 6).
Tests du moteur : `build\Release\HopTests.exe`. Recherche sans fenêtre : `dist\Hop.exe --query corbeille | Out-String`.

| Dossier | Rôle |
|---|---|
| `src/core` | inventaire, recherche, parcours des disques, historique ; sans interface |
| `src/ui` | fenêtre, dessin, icône de notification, travaux en arrière-plan |
| `tests` | tests du moteur sur un inventaire fictif |
