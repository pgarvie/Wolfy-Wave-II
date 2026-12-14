// =============================================================================
//  PLEXIS Labs — Wolfy Wave II
//  PresetBrowser.h : page PRESETS — navigation par catégories et étiquettes d'ambiance, recherche,
//                    enregistrement / suppression de presets utilisateur (fichiers .wwpreset dans <AppData>/PLEXIS Labs/WolfyWaveII)
// =============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "Controls.h"
#include "OscPanel.h"

class PresetBrowser : public juce::Component, private juce::ListBoxModel, private juce::TextEditor::Listener
{
public:
    explicit PresetBrowser (WolfyWaveProcessor& p) : proc (p)
    {
        using namespace PlexisTheme;
        // catégories (ALL, USER + liste)
        catNames.add ("ALL");
        for (auto& c : presetCategories()) catNames.add (c);
        catNames.add ("USER");
        for (int i = 0; i < catNames.size(); ++i)
        {
            auto* b = cats.add (new Chip (catNames[i].toUpperCase()));
            b->setRadioGroupId (7301);
            b->onClick = [this, i] { category = catNames[i]; rebuild(); };
            addAndMakeVisible (b);
        }
        cats[0]->setToggleState (true, juce::dontSendNotification);

        search.setTextToShowWhenEmpty ("Rechercher un preset...", textDim);
        search.setColour (juce::TextEditor::backgroundColourId, lcdBg); search.setColour (juce::TextEditor::textColourId, PlexisTheme::text);
        search.setColour (juce::TextEditor::outlineColourId, panelEdge); search.setColour (juce::TextEditor::focusedOutlineColourId, accent);
        search.setFont (font (14.0f)); search.addListener (this);
        addAndMakeVisible (search);

        list.setModel (this); list.setRowHeight (30);
        list.setColour (juce::ListBox::backgroundColourId, lcdBg); list.setColour (juce::ListBox::outlineColourId, panelEdge); list.setOutlineThickness (1);
        addAndMakeVisible (list);

        for (auto* e : { &nameEd, &tagsEd })
        {
            e->setColour (juce::TextEditor::backgroundColourId, lcdBg); e->setColour (juce::TextEditor::textColourId, PlexisTheme::text);
            e->setColour (juce::TextEditor::outlineColourId, panelEdge); e->setColour (juce::TextEditor::focusedOutlineColourId, accent);
            e->setFont (font (14.0f)); addAndMakeVisible (*e);
        }
        nameEd.setTextToShowWhenEmpty ("Nom du preset", textDim); tagsEd.setTextToShowWhenEmpty ("etiquettes separees par des virgules (ex. Warm, Dark)", textDim);
        for (auto& c : presetCategories()) catBox.addItem (c, catBox.getNumItems() + 1);
        catBox.setSelectedItemIndex (0, juce::dontSendNotification); addAndMakeVisible (catBox);
        saveBtn.onClick = [this] { doSave(); };  deleteBtn.onClick = [this] { doDelete(); };
        saveBtn.setTooltip ("Enregistrer l'etat courant comme preset utilisateur");
        deleteBtn.setTooltip ("Supprimer le preset utilisateur selectionne");
        addAndMakeVisible (saveBtn); addAndMakeVisible (deleteBtn);
        status.setFont (font (12.0f)); status.setColour (juce::Label::textColourId, textDim); addAndMakeVisible (status);
        rebuild();
    }
    ~PresetBrowser() override { list.setModel (nullptr); }

    // Appelé par la minuterie de l'éditeur : suit le preset courant et les changements de liste
    void sync()
    {
        const int cur = proc.getCurrentProgram(), n = proc.getNumPrograms();
        if (cur != lastProgram || n != lastCount) { if (n != lastCount) rebuild(); else { selectCurrent(); fillSaveFields(); } lastProgram = cur; lastCount = n; }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace PlexisTheme;
        auto panelAt = [&] (juce::Rectangle<float> r, const juce::String& title)
        {
            g.setColour (panel); g.fillRoundedRectangle (r, 6.0f);
            g.setColour (panelEdge); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
            auto bar = r.withHeight (28.0f).reduced (1.0f);
            g.setColour (headerStrip); g.fillRoundedRectangle (bar, 5.0f); g.fillRect (bar.withTop (bar.getBottom() - 6.0f));
            g.setColour (accentText); g.setFont (font (14.5f, true, 0.06f));
            g.drawText (title, (int) r.getX() + 12, (int) r.getY(), (int) r.getWidth() - 20, 28, juce::Justification::centredLeft);
        };
        panelAt ({ 0, 0, 178, 590 }, "CATEGORIES");
        panelAt ({ 188, 0, 880, 590 }, "PRESETS  (" + juce::String ((int) shown.size()) + " / " + juce::String (proc.getNumPrograms()) + ")");
        panelAt ({ 1078, 0, 698, 292 }, "ETIQUETTES D'AMBIANCE");
        panelAt ({ 1078, 302, 698, 288 }, "ENREGISTRER UN PRESET UTILISATEUR");
        g.setColour (textDim); g.setFont (font (12.0f));
        g.drawText ("Nom", 1098, 342, 120, 20, juce::Justification::centredLeft);
        g.drawText ("Categorie", 1098, 402, 120, 20, juce::Justification::centredLeft);
        g.drawText ("Etiquettes", 1098, 462, 120, 20, juce::Justification::centredLeft);
        g.drawText ("Dossier : " + proc.getUserPresetDir().getFullPathName(), 1098, 566, 660, 16, juce::Justification::centredLeft);
    }

    void resized() override
    {
        for (int i = 0; i < cats.size(); ++i) cats[i]->setBounds (10, 36 + i * 36, 158, 30);
        search.setBounds (198, 36, 860, 30);
        list.setBounds (198, 74, 860, 506);
        layoutTags();
        nameEd.setBounds (1098, 362, 658, 30); catBox.setBounds (1098, 422, 300, 30); tagsEd.setBounds (1098, 482, 658, 30);
        saveBtn.setBounds (1098, 526, 150, 32); deleteBtn.setBounds (1258, 526, 150, 32);
        status.setBounds (1420, 526, 340, 32);
    }

    // sélection de preset par programme (utilisé par les tests)
    const std::vector<int>& shownPrograms() const { return shown; }

private:
    class Chip : public juce::Button
    {
    public:
        explicit Chip (const juce::String& t) : juce::Button (t) { setClickingTogglesState (true); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paintButton (juce::Graphics& g, bool hover, bool) override
        {
            using namespace PlexisTheme;
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const bool on = getToggleState();
            g.setColour (on ? accentDim : (hover ? accentDim.withAlpha (0.4f) : lcdBg)); g.fillRoundedRectangle (r, 4.0f);
            g.setColour (on ? accent : panelEdge); g.drawRoundedRectangle (r, 4.0f, 1.0f);
            g.setColour (on ? juce::Colours::white : accentText); g.setFont (font (12.5f, true, 0.04f));
            g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
        }
    };

    // ---- modèle de liste -----------------------------------------------------------------
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        using namespace PlexisTheme;
        if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
        const auto& e = entries[(size_t) shown[(size_t) row]];
        if (selected) { g.setColour (accentDim.withAlpha (0.55f)); g.fillRect (0, 0, w, h - 1); g.setColour (accent); g.fillRect (0, 0, 3, h - 1); }
        else if (row % 2 == 1) { g.setColour (juce::Colours::white.withAlpha (0.025f)); g.fillRect (0, 0, w, h - 1); }
        g.setColour (selected ? juce::Colours::white : PlexisTheme::text); g.setFont (font (15.0f, selected));
        g.drawText (juce::String (shown[(size_t) row] + 1).paddedLeft ('0', 2) + "    " + e.name, 14, 0, 330, h, juce::Justification::centredLeft);
        g.setColour (accentText); g.setFont (font (12.5f, true));
        g.drawText (e.user ? e.category.toUpperCase() + "  (USER)" : e.category.toUpperCase(), 350, 0, 170, h, juce::Justification::centredLeft);
        g.setColour (textDim); g.setFont (font (12.5f));
        g.drawText (e.tags.joinIntoString ("  -  "), 530, 0, w - 540, h, juce::Justification::centredLeft);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent&) override { load (row); }
    void selectedRowsChanged (int) override {}
    void returnKeyPressed (int row) override { load (row); }
    void load (int row)
    {
        if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
        const int prog = shown[(size_t) row];
        if (prog != proc.getCurrentProgram()) proc.setCurrentProgram (prog);
        fillSaveFields(); lastProgram = proc.getCurrentProgram();
    }
    void textEditorTextChanged (juce::TextEditor& e) override { if (&e == &search) rebuild(); }

    // ---- filtrage ---------------------------------------------------------------------------
    void rebuild()
    {
        entries = proc.getPresetEntries();
        // étiquettes disponibles
        juce::StringArray all;
        for (auto& e : entries) for (auto& t : e.tags) all.addIfNotAlreadyThere (t);
        all.sort (true);
        if (all != tagNames)
        {
            tagNames = all; tagChips.clear();
            for (auto& t : tagNames)
            {
                auto* c = tagChips.add (new Chip (t));
                c->setToggleState (activeTags.contains (t), juce::dontSendNotification);
                c->onClick = [this, t, c] { if (c->getToggleState()) activeTags.addIfNotAlreadyThere (t); else activeTags.removeString (t); rebuild(); };
                addAndMakeVisible (c);
            }
            layoutTags();
        }
        shown.clear();
        const auto q = search.getText().trim();
        for (size_t i = 0; i < entries.size(); ++i)
        {
            const auto& e = entries[i];
            if (category == "USER" ? ! e.user : (category != "ALL" && e.category != category)) continue;
            bool ok = true; for (auto& t : activeTags) ok = ok && e.tags.contains (t);
            if (! ok) continue;
            if (q.isNotEmpty() && ! (e.name.containsIgnoreCase (q) || e.tags.joinIntoString (" ").containsIgnoreCase (q))) continue;
            shown.push_back ((int) i);
        }
        list.updateContent(); selectCurrent(); fillSaveFields();
        lastCount = proc.getNumPrograms(); lastProgram = proc.getCurrentProgram();
        repaint();
    }
    void selectCurrent()
    {
        const int cur = proc.getCurrentProgram();
        for (size_t r = 0; r < shown.size(); ++r) if (shown[r] == cur) { list.selectRow ((int) r, false, false); list.repaintRow ((int) r); return; }
        list.deselectAllRows();
    }
    void layoutTags()
    {
        int x = 1098, y = 40; const int maxX = 1756;
        for (auto* c : tagChips)
        {
            const int w = juce::jmax (60, (int) PlexisTheme::font (12.5f, true, 0.04f).getStringWidthFloat (c->getButtonText()) + 24);
            if (x + w > maxX) { x = 1098; y += 36; }
            c->setBounds (x, y, w, 28); x += w + 8;
        }
    }

    // ---- enregistrement ---------------------------------------------------------------------
    void fillSaveFields()
    {
        const int cur = proc.getCurrentProgram();
        if (! juce::isPositiveAndBelow (cur, (int) entries.size())) return;
        const auto& e = entries[(size_t) cur];
        nameEd.setText (e.user ? e.name : e.name + " (copie)", false);
        const int ci = presetCategories().indexOf (e.category); catBox.setSelectedItemIndex (ci >= 0 ? ci : presetCategories().size() - 1, juce::dontSendNotification);
        tagsEd.setText (e.tags.joinIntoString (", "), false);
        deleteBtn.setEnabled (e.user);
    }
    void doSave()
    {
        juce::String err;
        juce::StringArray t; t.addTokens (tagsEd.getText(), ",", ""); t.trim(); t.removeEmptyStrings();
        if (proc.saveUserPreset (nameEd.getText(), presetCategories()[juce::jmax (0, catBox.getSelectedItemIndex())], t, err))
        { status.setColour (juce::Label::textColourId, PlexisTheme::accentText); status.setText ("Preset enregistre : " + nameEd.getText().trim(), juce::dontSendNotification); category = "ALL"; cats[0]->setToggleState (true, juce::dontSendNotification); rebuild(); }
        else { status.setColour (juce::Label::textColourId, juce::Colour (0xffff8a80)); status.setText (err, juce::dontSendNotification); }
    }
    void doDelete()
    {
        juce::String err;
        if (proc.deleteUserPreset (proc.getCurrentProgram(), err)) { status.setColour (juce::Label::textColourId, PlexisTheme::accentText); status.setText ("Preset supprime", juce::dontSendNotification); rebuild(); }
        else { status.setColour (juce::Label::textColourId, juce::Colour (0xffff8a80)); status.setText (err, juce::dontSendNotification); }
    }

    WolfyWaveProcessor& proc;
    juce::StringArray catNames, tagNames, activeTags; juce::String category { "ALL" };
    juce::OwnedArray<Chip> cats, tagChips;
    juce::TextEditor search, nameEd, tagsEd; juce::ComboBox catBox; juce::ListBox list { "presets", nullptr };
    ActionButton saveBtn { "ENREGISTRER" }, deleteBtn { "SUPPRIMER" };
    juce::Label status;
    std::vector<PresetEntry> entries; std::vector<int> shown;
    int lastProgram = -1, lastCount = -1;
};
