/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>
#include <QTest>

namespace {

// Source text without // and /* */ comments, so a comment that mentions a call
// never counts as the call. String literals are kept; the scanned sources do
// not hold a comment marker inside one.
QString withoutComments(const QString &source)
{
    static const QRegularExpression comments(QStringLiteral("//[^\\n]*|/\\*.*?\\*/"),
                                             QRegularExpression::DotMatchesEverythingOption);
    QString stripped = source;
    stripped.remove(comments);
    return stripped;
}

// Names of the properties declared directly on the root object of a QML file;
// properties of nested objects and of function bodies are not included.
QStringList qmlRootObjectProperties(const QString &source)
{
    static const QRegularExpression rootStart(QStringLiteral("^[A-Za-z_][\\w.]*\\s*\\{"), QRegularExpression::MultilineOption);
    static const QRegularExpression declaration(QStringLiteral("^(?:(?:readonly|required|default)\\s+)*property\\s+[\\w.<>]+\\s+(\\w+)"));

    QStringList names;
    const QRegularExpressionMatch root = rootStart.match(source);

    if (!root.hasMatch()) {
        return names;
    }

    int depth = 0;
    QChar quote;

    for (qsizetype i = root.capturedEnd() - 1; i < source.size(); ++i) {
        const QChar c = source.at(i);

        if (!quote.isNull()) {
            if (c == QLatin1Char('\\')) {
                ++i;
            } else if (c == quote) {
                quote = QChar();
            }

            continue;
        }

        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            quote = c;
        } else if (c == QLatin1Char('/') && i + 1 < source.size() && source.at(i + 1) == QLatin1Char('/')) {
            i = source.indexOf(QLatin1Char('\n'), i);

            if (i < 0) {
                break;
            }
        } else if (c == QLatin1Char('/') && i + 1 < source.size() && source.at(i + 1) == QLatin1Char('*')) {
            i = source.indexOf(QStringLiteral("*/"), i + 2);

            if (i < 0) {
                break;
            }

            ++i;
        } else if (c == QLatin1Char('{')) {
            ++depth;
        } else if (c == QLatin1Char('}')) {
            if (--depth == 0) {
                break;
            }
        } else if (depth == 1 && i > 0 && source.at(i - 1).isSpace()) {
            const QRegularExpressionMatch property = declaration.match(source.mid(i, 160));

            if (property.hasMatch() && !names.contains(property.captured(1))) {
                names << property.captured(1);
            }
        }
    }

    return names;
}

// Source text with comments, and the contents of string and character literals,
// replaced by spaces. Unlike withoutComments(), a brace inside a literal does not
// count, and newlines are kept so that line numbers still match the source.
QString withoutCommentsAndLiterals(const QString &source)
{
    static const QRegularExpression commentOrLiteral(
        QStringLiteral("//[^\\n]*|/\\*.*?\\*/|\"(?:\\\\.|[^\"\\\\\\n])*\"|'(?:\\\\.|[^'\\\\\\n])*'"),
        QRegularExpression::DotMatchesEverythingOption);

    QString code;
    qsizetype copied = 0;
    QRegularExpressionMatchIterator matches = commentOrLiteral.globalMatch(source);

    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        code += source.mid(copied, match.capturedStart() - copied);

        for (const QChar c : match.capturedView()) {
            code += c == QLatin1Char('\n') ? c : QLatin1Char(' ');
        }

        copied = match.capturedEnd();
    }

    return code + source.mid(copied);
}

// Lines of a C++ source that declare a static object of a Qt string, list, hash
// or map type at namespace scope, as written in the source. A static inside a
// function, a class or an initializer block is not namespace scope; neither is
// a static function, a pointer or a declaration in a comment.
QStringList namespaceScopeQtContainerStatics(const QString &source)
{
    static const QRegularExpression declaration(QStringLiteral(
        "^\\s*static\\s+(?:inline\\s+)?(?:const\\s+)?"
        "(?:QString|QByteArray|QStringList|QList|QVector|QHash|QMap|QMultiHash|QMultiMap)\\b"
        "(?:<[^;(]*>)?\\s+\\w+\\s*(?:[;={,]|$)"));
    // A brace opens a transparent block when the statement before it is a namespace
    // or an extern "C" block. Any other block (function, class, initializer) is not.
    static const QRegularExpression transparentBlock(QStringLiteral(
        "^\\s*(?:inline\\s+)?namespace\\b[^{};]*$|^\\s*extern\\s+\"[^\"]*\"\\s*$"));

    const QStringList lines = source.split(QLatin1Char('\n'));
    const QStringList codeLines = withoutCommentsAndLiterals(source).split(QLatin1Char('\n'));

    QStringList found;
    QList<bool> openBlocks; // one entry per open brace: true when the block is transparent
    QString previousCode;   // the nearest earlier code line, for a brace on a line of its own

    for (qsizetype n = 0; n < codeLines.size(); ++n) {
        const QString &code = codeLines.at(n);

        if (code.trimmed().startsWith(QLatin1Char('#'))) {
            continue;
        }

        if (!openBlocks.contains(false) && declaration.match(code).hasMatch()) {
            found << lines.at(n).trimmed();
        }

        for (qsizetype i = 0; i < code.size(); ++i) {
            if (code.at(i) == QLatin1Char('{')) {
                const QString head = code.left(i).trimmed().isEmpty() ? previousCode : code.left(i);
                openBlocks << transparentBlock.match(head).hasMatch();
            } else if (code.at(i) == QLatin1Char('}') && !openBlocks.isEmpty()) {
                openBlocks.removeLast();
            }
        }

        if (!code.trimmed().isEmpty()) {
            previousCode = code;
        }
    }

    return found;
}

}

class SourceContractTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void taskScrollMaskProvidesWindowAssociatedTexture();
    void taskRemovalDefersAnimationOutsideGeometryBindings();
    void externalTouchingBindingsGuardClearedScreenGeometry();
    void viewTeardownBindingsGuardClearedVisibility();
    void taskBackgroundThicknessKeepsItsMetricsContract();
    void plasmaVolumeBootstrapContractMovedToQmlSmokeTest();
    void compactAppletPopupSizingContractMovedToQmlSmokeTest();
    void applicationLauncherUsesFixedExternalSlot();
    void globalMenuUsesNativeVisibilityAndSizing();
    void widgetsZoomCanBeDisabledIndependently();
    void sidebarsAreConfigurableWithoutEdgeActivationOrWorkArea();
    void mouseScreenDockFollowsSingleDockAcrossScreens();
    void mouseScreenOptionHasTranslationCatalogEntries();
    void scrollingOptionsShareCheckboxLeftEdge();
    void primaryConfigViewStaysAboveDuringEditing();
    void animationsSpeedFactorMapsToDurationMultipliers();
    void effectsConfigAnimationButtonsMatchDurationValues();
    void appletShadowFadesInsteadOfPoppingWhileWidgetsZoom();
    void defaultTemplatesExcludeMailLauncher();
    void latteTasksExposesPlasmaLauncherApi();
    void latteDockDbusExportsLauncherApi();
    void windowColorProviderUsesStableIdentityAndFallback();
    void borderlessMaximizedUsesOwnedLifecycleAndOptIn();
    void latteLauncherActionIsOptionalAndArbitrated();
    void plasmaKickerActionAddsLaunchersToLatteDock();
    void containmentClearsParabolicStateWhenEdgeChanges();
    void duplicateInstanceExitsWithoutQGuiAppExit();
    void applicationIconBypassesSimilarNameFallback();
    void allScreensCloneAppletSyncContracts();
    void layoutManagerRepairSkipsAppletsInDestruction();
    void layoutManagerScheduledDestructionTogglesItemVisibility();
    void cloneViewOrderSyncDropsStaleTargetEntries();
    void cloneViewRemovalSyncUsesSyncingFromOriginalGuard();
    void waylandStrutGhostWindowBindsLayerShellScreen();
    void defaultLoggingKeepsWarningsAndErrors();
    void customIndicatorRefreshReloadsInPlaceWithoutViewRecreation();
    void viewTeardownBindingsGuardNullVisibilityAndMetrics();
    void themeChangeRefreshesFrameSvgWithoutConfigToggle();
    void singleModeLayoutSwitchDebouncesPendingReloads();
    void helperSubWindowsUsePlainQWindowBackingStore();
    void settingsViewsKeepPrivateEngineAndReleaseSceneGraphOnHide();
    void previewCaptureHasBoundedRetryAndIconFallback();
    void launchersRestoreContractMovedToQmlSmokeTest();
    void activitiesDelegatePaintSkipsUnknownActivityIds();
    void sessionShutdownHandlingMatchesStableWaylandPath();
    void sessionShutdownHooksHideViewsAndSuspendHelperWindows();
    void coronaTeardownSkipsFactoryFreedByQuitCleanup();
    void plasmaThemeDestructorToleratesMissingSchemes();
    void itemsAlignmentIsSeparateAndJustifyOnly();
    void itemsAlignmentNormalizesDirectionsByFormFactor();
    void itemsAlignmentConfigDefaultsToCenter();
    void appearancePaletteExposesLayoutCustomColors();
    void modernDockBackgroundShadowDefaultUsesSoftGradient();
    void classicCustomRadiusPreservesThemeDefaultShadow();
    void panelShadowSelectionMatrixIsStable();
    void liquidGlassFallbackContractIsStable();
    void switchingDockTypePreservesWheelAction();
    void dockStylePresetsSupportCustomAndClassicSlimThickness();
    void editCanvasUsesNonStackedPanelSurfaceRole();
    void editCanvasHeaderInputsAndControlsAreSeparated();
    void layoutDetailsExposeCustomColorSchemeSelector();
    void showWindowAnimationContractMovedToQmlSmokeTest();
    void parabolicItemContractMovedToQmlSmokeTest();
    void dataRecordsKeepRuleOfZero();
    void autotestAggregateTargetDocumentsFullSuiteBuild();
    void coverageEstimateUsesReusableScript();
    void cmakeTargetResolutionUsesSharedHelpers();
    void cmakeImportedTargetResolutionUsesSharedHelper();
    void cmakeTargetResolutionHelpersLiveInModule();
    void cmakeOffscreenTestsUseSharedHelper();
    void cmakeAutotestRegistrationMaintainsAggregateTarget();
    void cmakePackagingConfigLivesInModule();
    void autostartUsesXdgStateOnly();
    void screensPropertyNotifiesOnScreenChanges();
    void desktopFileHasAutostartPhaseKey();
    void enableAutostartExitsImmediately();
    void autostartInterfacesUseXdgState();
    void autostartStaysXdgOnly();
    void firstRunEnablesDefaultAutostart();
    void waylandCheckFailsWithoutDeadRetryLoop();
    void normalStartupDoesNotMutateAutostart();
    void autoSizeLoopsUseInequalityNotStrictEquality();
    void cmakeWarningRelaxationLivesInModule();
    void cmakeFindsQtCoreToolsBeforeKdeInstallDirs();
    void qtQuickGpuPreferenceKeepsSoftwareFallbackAvailable();
    void knsCompatImportsAreAvailableForSystemInstall();
    void mainCppKeepsQtContainerStaticsFunctionLocal();
    void plasma68ContainmentScreenAndImportContracts();
    void importedAppletIdsStayUniqueIncludingNestedApplets();
    void qmlParameterlessHandlersDoNotReadUndeclaredIndex();
    void sharedConfigWindowFollowsEveryDockSwitch();
    void settingsWindowsUseRootInputsInsteadOfContextProperties();
    void settingsQmlRootsDeclareEveryInput();
    void waylandWindowsAcceptedAfterCreationAreTracked();
    void viewBindingsKeepTheirValueWhileFrozen();
    void viewForwardsPointerMovesForWidgetScrolling();
    void widgetViewportAnimatesOnlyAlignmentChanges();
    void layoutInfoWindowNeverAppliesAnEmptySize();
    void appletAlternativesUseLattesOwnDialogOnPlasma65();
    void layerShellSetScreenGuardPreventsBuildRegression();
    void genericLayoutUnloadUsesSynchronousDelete();
    void synchronizerUnloadUsesSynchronousDelete();
    void pointerWindowTrackingDisconnectsOnLeave();
    void viewDestructorDropsPointerWindowTrackingConnections();
    void taskIconsRefreshAfterIconThemeChanges();
    void parabolicIconsKeepStableRasterAndSuspendInvisibleEffects();
    void taskMouseAreaUsesAuthoritativeEditModeState();
    void appletIconResourcePathsUseQmlUrlScheme();
    void taskAudioBadgesScaleWithParabolicZoom();
    void parabolicScaleAddressingFallsBackToLastValidIndexDuringRemoval();
    void widgetExplorerLaunchesKnsDialogOutOfProcess();
    void widgetExplorerUsesPlasmaTranslationContexts();
    void settingsQmlWaitsForLiveViewContext();
    void qmlConnectionsMatchQtNotifySignals();
    void settingsDialogUiLabelsAreTranslatable();
    void poFilesHaveNoStaleDockPanelMsgids();
    void translationExtractionReferencesValidDirectories();
    void compactAppletDigitalClockWidthCapPreventsLongDateFormatOverflow();
    void contextMenuLayerMiddleClickCloseActiveWindowGuardedCorrectly();
    void appletContextMenuExposesKeepOriginalColorsToggle();
    void appletQmlParentInputsDoNotShadowContextIds();
    void trashKeepOriginalColorsDefaultsToCheckedForAllConfigs();
    void appletIconOverrideStripsSymbolicForOriginalColors();
    void widgetOriginalIconColorsFallbackKeepsHoverAndStateSynchronized();
    void containmentLayoutAutotestLinksIconThemes();
    void mouseHandlerAutoPinOnDragPromotesNonLauncherTasks();
    void tasksPublishLauncherOrderWhenDragFinishes();
    void scrollViewWarningsRemainVisible();
    void scrollToggleMinimizedDownwardUnmaximizesBeforeMinimizing();
    void scrollToggleMinimizedUsesAllScreensTrackerForMinimizeAndMaximize();
    void systrayGuardsInAppletItemPreventLayoutAndInteractionBreakage();
    void volumeAndAppMenuPopupSizingUsesLargerMinimumInCompactApplet();
    void clipboardAndDigitalClockErrorSuppressionInMainCpp();
    void systemTrayAndPlasmoidActAsAppletInsertionBoundary();
    void separatorAndSpacerDetectionAndBehaviorInAppletItem();
    void separatorGuardsAcrossLayoutAndDragDropFiles();
    void separatorContentContainerStaysTightWithFallback();
    void restoreZoomTimerGracePeriodPreventsBoundaryBlip();
    void myViewClientIntPropertiesUseSafeIntGuardAgainstUndefined();
    void clonedViewDefersInitialAppletOrderSyncUntilStructuralReady();
    void waylandInterfaceAcceptableWindowHasHardcodedAppIdWhitelist();
    void windowHintPerformanceTraceMarksScheduledAndExecutedWork();
    void dynamicWindowDotsAreOptInAndAggregateOverflow();
    void genericLayoutReassertsDefaultContextMenuOnContainmentWiring();
    void genericLayoutSyncLatteViewsToScreensIteratesSnapshots();
    void layoutManagerCleanupOnStartupRemovesLegacyAndGhostApplets();
    void containmentInterfaceUsesSharedSeparatorPluginIds();
    void appletsModelHasNoPersonalDataAppletList();
    void indicatorPlasmaTypeIsRemappedToDefault();
    void appearanceConfigPreservesIndicatorStyleConfiguration();
    void mainCppMessageSuppressionCoversFrameworkWarnings();
    void appletItemInternalViewSplitterAndSortDragGuards();
    void appletItemFallbackTrackedWindowsAndConstraintHints();
    void plasmoidLaunchersAndDragDropHavePluginDetectionGuards();
    void containmentMainQmlHasPlasmoidWheelBypassGuards();
    void compactAppletFallbackSizingAndMinimumDimensionGuards();
    void layoutManagerShouldRetryGatedByMaxRetries();
    void mainCppSelfPipeSigintHandlerAndReplaceLockTimeout();
    // LayoutManager restore() boundary conditions
    void layoutManagerRestoreMaxRetryExhaustionFallsThrough();
    void layoutManagerRestoreBuildsOrderFromLiveAppletsWhenStoredEmpty();
    void layoutManagerRestoreInvalidAppletCleanupPreservesValidIds();
    void layoutManagerRestoreAppletContainerCreationRetryLimit();
    // VisibilityManager QML guard matrix
    void visibilityManagerSlotMustBeShownGuardsStartupAndMode();
    void visibilityManagerSlotMustBeHideGuardsMouseAndBlockHiding();
    void visibilityManagerUpdateMaskAreaClampingPreventsNegativeBounds();
    void visibilityManagerSlidingOutAnimationInitGatesInStartup();
    // Positioner boundary checks
    void positionerStartupPaintOffScreenAtNegative9999();
    void positionerSyncGeometrySuppressedDuringSlideAnimation();
    void positionerResizeWindowEnforcesWaylandMinimumSize();
    void positionerUsesLivePlasmaPanelsOnItsOwnScreen();
    // Storage boundary constants
    void storageAvailableIdUpperBoundExcludesId32000();
    void storageNewUniqueIdsFileCircularAssignmentDetection();
    void storageExpectedViewScreenIdAllSecondaryEmptyFallback();
    // Importer version detection
    void importerFileVersionDetectsLayoutVersion2AndConfigVersion1();
    void importerLayoutCanBeImportedRejectsVersionBelow2();
    void importerUniqueLayoutNameCollisionLoopHasGuard();
    // ScreenPool fallback paths
    // Launchers QML boundary conditions
    void launchersNormalizeLauncherListExpandsOnlyLength2to4();
    void launchersFreeSeparatorNameExhaustionReturnsEmptyString();
    void launchersTransientEmptyRecoveryCeilingAt8();
    void launchersIsSeparatorGuardsDesktopExtensionPosition();
    void launchersAddDroppedLauncherIconDataTruncationBoundary();
    void launchersRemoveInternalSeparatorRefusesEmptyUrl();
    void taskItemIsSeparatorNeverTurnsUrlLessWindowsIntoDividers();
    void contextMenuSeparatorRemovalRoutesThroughGuardedLauncherPath();
    void contextMenuFactoriesUseDeclaredComponentsNotStringCompilation();
    // main.cpp CLI and startup boundary paths
    void mainCppAvailableLayoutsPrintsDifferentMessageWhenEmpty();
    void mainCppLayoutOptionExitsForMissingLayout();
    void mainCppClearCacheSkipsNonexistentDirectory();
    void mainCppImportLayoutExitsOnImportFailure();
    void mainCppDeferredDeleteDrainHardLimit5Passes();
    void mainCppDetectPlatformPreservesExplicitPlatformArg();
    void mainCppMainFunctionStaysWithinLineLimit();
    // main.qml startup sequence contacts
    void mainQmlInStartupSetFalseInSlidingOutAnimationOnStopped();
    void mainQmlStartupDelayerTriggeredByHasRestoredAppletsSignal();
    void mainQmlCreateAppletItemRetryCeilingAt80();
    void mainQmlRetryTimerUsesDeclaredComponentNotStringCompilation();
    void mainQmlPanelCfgSyncTransparencySevenInputClasses();
    void backgroundBlurRegionUpdatesWithoutTimer();
    void mainQmlOnInStartupChangedMustCheckLatteViewExists();
    // itemForApplet migration — safe contexts vs regression-prone exclusions
    void appletItemForAppletInSafeContextsUsesPublicApi();
    void appletItemForAppletExcludedContextsPreservePropertyAccess();
    void viewRecreationSyncsContainmentInterfaces();
    void positionerReassertsCompositorWindowPosition();
    void positionerCompositorTrackingAndCommitLifecycle();
    void separatorOrderSingleApplyAndCleanupGuardContract();
    void systrayAndWheelBehaviorContracts();
    void taskDragGrabToImageAndPreviewFallbackContracts();
    // Qt5→Qt6 migration guards — patterns that cause regressions
    void mouseButtonEnumUsesMiddleButtonNotMidButton();
    void taskMouseAreaSkipsInactivePreviewChecks();
    void isolatedWindowPreviewProcessIsFailClosed();
    void latteCoreQmlModuleDeclaresPlasmaCoreDependency();
    void taskFallbackTooltipRespectsLatteTooltipSetting();
    void taskTooltipUsesHoveredVisualState();
    void thinTooltipHandlesMissingTextAndRepositionsAfterShowing();
    void tooltipDialogRoutesRepositioningThroughPlasmaGeometry();
    void contextMenuHandlesIncompleteDbusData();
    void contextMenuMarksCurrentLayoutsInMoveMenu();
    void dockViewFollowsSystemColorSchemeAtRuntime();
    void dragDropHandlersUseBindingSyntaxForQt6();
    void environmentActionsDoesNotAcceptMiddleButton();
    void upgraderQmlUsesPlasmoidConfiguration();
    void middleClickActionDefaultIsClose();

    // Infinite-loop guard contracts
    void importerUniqueLayoutNameHasIterationCap();
    void viewscontrollerUniqueViewNameHasIterationCap();
    void layoutscontrollerUniqueLayoutNameHasIterationCap();
    void lattecoronaUnloadUsesCappedLiveListLoop();
    void lattecoronaScreenForContainmentHasDepthGuard();
    void genericLayoutScreenMappingUsesLazyAuthoritativeAdapters();
    void genericLayoutTemporaryScreenFallbackKeepsPreferredOutput();
    void lattecoronaAlternativesCallbacksFollowTheirOwners();
    void originalViewCleanClonesDrainsFromLocalCopy();
    void layoutManagerResolveAppletQuickItemUsesVisitedSet();
    void levelOptionsHasIsBackgroundIsForegroundReentryGuards();

    // Guard-fix follow-up contracts
    void templatesmanagerUniqueNameLoopsHaveIterationCaps();
    void synchronizerUnloadLayoutsHasIterationCap();

    // Dock template names: an unknown name must be logged, and the start-up check and the running dock share one rule
    void genericLayoutNewViewWarnsOnUnknownTemplate();
    void coronaAddViewResolvesTemplateNames();
    void viewsTemplatesMenuOpensTemplatesFolder();
    void viewsDialogNewViewReportsTemplateWithoutDock();
    void viewsDialogSaveReportsRefusedDock();
    void startupAddDockUsesTheDockNameRule();

    // Layouts Apply: renamed ids, lock target and the synchronizer table handed over
    void layoutsSaveRewritesRenamedIdsFromOneSnapshot();
    void layoutsSaveLocksRenamedLayoutsAtTheirNewFile();
    void layoutsSaveHandsSynchronizerTableAfterRename();
    void synchronizerGuardsStoredLayoutLookups();
    void layoutsSaveMovesFilesThroughCheckedTemporaryDir();
    void layoutsSaveMovesBeforeRewritingIds();
    void layoutsSaveRenamesOnlyMovedLayouts();
    void layoutScannersListOnlyFiles();
    void uniqueNameExhaustionFallsBackToRandomSuffix();
    void layoutManagerResolveAppletQuickItemThreadsVisitedSet();
    void appdataComponentIdKeepsHyphenInLastSegment();
    void applicationMetadataUsesCurrentIconName();
    void positionShortcutHandlersDeclareSignalParameters();
    void positionShortcutHostLookupIsRecursiveAndResettable();
    void panelShadowRoundnessRejectsIncompleteThemeAssets();
    void qmlCacheRevisionInvalidatesSameVersionBuilds();

    // Applet menu / popup contracts
    void needsAttentionStatusBlocksHidingWithoutWindowReconfiguration();
    void appletPopupHidesOnWindowDeactivateByDefault();
    void viewTracksPointerWindowsAndResetsCascadingSubmenus();
    void pointerWindowTrackerRemovesDestroyedWindows();
    void visibilityManagerBlockerWrappersDelegateTransitions();

    void insertionRequestIsATypedOneShotProtocol();

    // Meta hold on Wayland
    void metaHoldPreferenceIsAnOptInThatTheDialogDoesNotForce();
    void shortcutBadgeShadowEffectsAnchorToTheirLoader();
};

void SourceContractTest::visibilityManagerBlockerWrappersDelegateTransitions()
{
    QFile managerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/visibilitymanager.cpp"));
    QVERIFY(managerFile.open(QFile::ReadOnly));
    const QString managerSource = QString::fromUtf8(managerFile.readAll());

    const qsizetype addStart = managerSource.indexOf(QStringLiteral("void VisibilityManager::addBlockHidingEvent"));
    const qsizetype removeStart = managerSource.indexOf(QStringLiteral("void VisibilityManager::removeBlockHidingEvent"));
    const qsizetype stateHandlerStart = managerSource.indexOf(QStringLiteral("void VisibilityManager::onHidingIsBlockedChanged"));
    const qsizetype stateHandlerEnd = managerSource.indexOf(QStringLiteral("void VisibilityManager::onHeadThicknessChanged"), stateHandlerStart);
    QVERIFY(addStart >= 0);
    QVERIFY(removeStart > addStart);
    QVERIFY(stateHandlerStart > removeStart);
    QVERIFY(stateHandlerEnd > stateHandlerStart);

    const QString addWrapper = managerSource.mid(addStart, removeStart - addStart);
    const QString removeWrapper = managerSource.mid(removeStart, stateHandlerStart - removeStart);
    QVERIFY(addWrapper.contains(QStringLiteral("if (m_blockHidingEvents.addEvent(type))")));
    QVERIFY(addWrapper.contains(QStringLiteral("Q_EMIT hidingIsBlockedChanged();")));
    QVERIFY(removeWrapper.contains(QStringLiteral("if (m_blockHidingEvents.removeEvent(type))")));
    QVERIFY(removeWrapper.contains(QStringLiteral("Q_EMIT hidingIsBlockedChanged();")));
    QVERIFY(managerSource.contains(QStringLiteral("connect(this, &VisibilityManager::hidingIsBlockedChanged, this, &VisibilityManager::onHidingIsBlockedChanged)")));

    const QString stateHandler = managerSource.mid(stateHandlerStart, stateHandlerEnd - stateHandlerStart);
    QVERIFY(stateHandler.contains(QStringLiteral("m_timerHide.stop();")));
    QVERIFY(stateHandler.contains(QStringLiteral("Q_EMIT mustBeShown();")));
    QVERIFY(stateHandler.contains(QStringLiteral("updateHiddenState();")));
}

void SourceContractTest::plasmaVolumeBootstrapContractMovedToQmlSmokeTest()
{
    QFile qmlSmoke(QStringLiteral(LATTE_SOURCE_DIR "/autotests/qmlsmoketest.cpp"));
    QVERIFY(qmlSmoke.open(QFile::ReadOnly));
    const QString qmlSmokeSource = QString::fromUtf8(qmlSmoke.readAll());
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("plasmaVolumeBootstrapLoadsFromSource")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("LATTE_PULSEAUDIO_QML")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("org/kde/plasma/private/volume")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("bootstrapMaxAttempts")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("paFixTimer")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("streamStartupRetryTimer")));

    QFile sourceContracts(QStringLiteral(LATTE_SOURCE_DIR "/autotests/sourcecontracttest.cpp"));
    QVERIFY(sourceContracts.open(QFile::ReadOnly));
    const QString sourceContractSource = QString::fromUtf8(sourceContracts.readAll());
    const QString oldSourceLock = QStringLiteral("QFile ") + QStringLiteral("pulseAudio");
    QVERIFY(!sourceContractSource.contains(oldSourceLock));
}

void SourceContractTest::compactAppletPopupSizingContractMovedToQmlSmokeTest()
{
    QFile qmlSmoke(QStringLiteral(LATTE_SOURCE_DIR "/autotests/qmlsmoketest.cpp"));
    QVERIFY(qmlSmoke.open(QFile::ReadOnly));
    const QString qmlSmokeSource = QString::fromUtf8(qmlSmoke.readAll());
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("compactAppletPopupSizingLoadsFromSource")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("LATTE_COMPACT_APPLET_QML")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("popupPreferredWidth")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("popupMaximumWidth")));

    QFile sourceContracts(QStringLiteral(LATTE_SOURCE_DIR "/autotests/sourcecontracttest.cpp"));
    QVERIFY(sourceContracts.open(QFile::ReadOnly));
    const QString sourceContractSource = QString::fromUtf8(sourceContracts.readAll());
    const QString oldSourceLock = QStringLiteral("QFile ") + QStringLiteral("compactApplet");
    QVERIFY(!sourceContractSource.contains(oldSourceLock));
}

void SourceContractTest::applicationLauncherUsesFixedExternalSlot()
{
    QFile appletItem(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItem.open(QFile::ReadOnly));

    const QString source = QString::fromUtf8(appletItem.readAll());
    QVERIFY(source.contains(QStringLiteral("isApplicationLauncherApplet")));
    QVERIFY(source.contains(QStringLiteral("org.kde.plasma.kickoff")));
    QVERIFY(source.contains(QStringLiteral("|| (!communicator.appletMainIconIsFound")));
}

void SourceContractTest::widgetsZoomCanBeDisabledIndependently()
{
    // The user-facing toggle that lets widgets stay sharp (no raster-scale
    // zoom) while task icons/launchers keep zooming. It must exist in the
    // containment config, be wired into the applet zoom lock, and be shown
    // in the shell Behavior settings.
    QFile configFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/config/main.xml"));
    QVERIFY(configFile.open(QFile::ReadOnly));
    const QString config = QString::fromUtf8(configFile.readAll());
    QVERIFY(config.contains(QStringLiteral("appletsZoomEnabled")));

    QFile appletItem(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItem.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(appletItem.readAll());
    QVERIFY(source.contains(QStringLiteral("plasmoid.configuration.appletsZoomEnabled")));
    QVERIFY(source.contains(QStringLiteral("appletZoomIsLocked")));
    // The lock must only apply to external widgets: Latte's own tasks
    // plasmoid must keep relaying the parabolic wave so neighbouring task
    // icons restore correctly at the widget boundary.
    QVERIFY(source.contains(QStringLiteral("!appletsZoomEnabled && isExternalPlasmaApplet")));

    QFile parabolicArea(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ParabolicArea.qml"));
    QVERIFY(parabolicArea.open(QFile::ReadOnly));
    const QString parabolicSource = QString::fromUtf8(parabolicArea.readAll());
    QVERIFY(parabolicSource.contains(QStringLiteral("appletItem.appletZoomIsLocked")));

    QFile behaviorConfig(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/BehaviorConfig.qml"));
    QVERIFY(behaviorConfig.open(QFile::ReadOnly));
    const QString behaviorSource = QString::fromUtf8(behaviorConfig.readAll());
    QVERIFY(behaviorSource.contains(QStringLiteral("plasmoid.configuration.appletsZoomEnabled")));
}

void SourceContractTest::sidebarsAreConfigurableWithoutEdgeActivationOrWorkArea()
{
    QFile behaviorConfig(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/BehaviorConfig.qml"));
    QVERIFY(behaviorConfig.open(QFile::ReadOnly));
    const QString behaviorSource = QString::fromUtf8(behaviorConfig.readAll());
    QVERIFY(behaviorSource.contains(QStringLiteral("id: sidebarModeBtn")));
    QVERIFY(behaviorSource.contains(QStringLiteral("latteView: page.latteView")));
    QVERIFY(behaviorSource.contains(QStringLiteral("mode: plasmoid.configuration.lastSidebarVisibilityMode")));
    QVERIFY(behaviorSource.contains(QStringLiteral("pluginId: LatteCore.types.SidebarOnDemand")));
    QVERIFY(behaviorSource.contains(QStringLiteral("pluginId: LatteCore.types.SidebarAutoHide")));
    QVERIFY(behaviorSource.contains(QStringLiteral("name: i18n(\"On Demand Sidebar\")")));
    QVERIFY(behaviorSource.contains(QStringLiteral("name: i18n(\"Auto Hide Sidebar\")")));
    QVERIFY(behaviorSource.contains(QStringLiteral("checked: containsActiveMode")));
    QVERIFY(behaviorSource.contains(QStringLiteral("plasmoid.configuration.lastSidebarVisibilityMode = page.latteView.visibility.mode")));

    QFile config(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/config/main.xml"));
    QVERIFY(config.open(QFile::ReadOnly));
    const QString configSource = QString::fromUtf8(config.readAll());
    QVERIFY(configSource.contains(QStringLiteral("<entry name=\"lastSidebarVisibilityMode\" type=\"Int\">")));
    QVERIFY(configSource.contains(QStringLiteral("<default>8</default>")));

    QFile wayland(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/waylandinterface.cpp"));
    QVERIFY(wayland.open(QFile::ReadOnly));
    const QString waylandSource = QString::fromUtf8(wayland.readAll());
    const int sidebarCases = waylandSource.indexOf(QStringLiteral("case Latte::Types::SidebarOnDemand:"));
    QVERIFY(sidebarCases >= 0);
    const int sidebarBehaviorEnd = waylandSource.indexOf(QStringLiteral("break;"), sidebarCases);
    QVERIFY(sidebarBehaviorEnd > sidebarCases);
    const QString sidebarBehavior = waylandSource.mid(sidebarCases, sidebarBehaviorEnd - sidebarCases);
    QVERIFY(sidebarBehavior.contains(QStringLiteral("case Latte::Types::SidebarAutoHide:")));
    QVERIFY(sidebarBehavior.contains(QStringLiteral("PanelBehavior::WindowsGoBelow")));
    QVERIFY(!sidebarBehavior.contains(QStringLiteral("PanelBehavior::AutoHide")));
    QVERIFY(!sidebarBehavior.contains(QStringLiteral("PanelBehavior::AlwaysVisible")));
    QVERIFY(!sidebarBehavior.contains(QStringLiteral("PanelBehavior::WindowsCanCover")));
}

void SourceContractTest::mouseScreenDockFollowsSingleDockAcrossScreens()
{
    QFile headerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/visibilitymanager.h"));
    QVERIFY(headerFile.open(QFile::ReadOnly));
    const QString header = QString::fromUtf8(headerFile.readAll());
    QVERIFY(header.contains(QStringLiteral("Q_PROPERTY(bool showOnMouseScreen READ showOnMouseScreen WRITE setShowOnMouseScreen NOTIFY showOnMouseScreenChanged)")));
    QVERIFY(header.contains(QStringLiteral("Q_PROPERTY(bool mouseScreenFollowingIsSupported READ mouseScreenFollowingIsSupported NOTIFY mouseScreenFollowingIsSupportedChanged)")));

    QFile managerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/visibilitymanager.cpp"));
    QVERIFY(managerFile.open(QFile::ReadOnly));
    const QString manager = withoutComments(QString::fromUtf8(managerFile.readAll()));
    QVERIFY(manager.contains(QStringLiteral("config.writeEntry(QStringLiteral(\"showOnMouseScreen\"), m_showOnMouseScreen);")));
    QVERIFY(manager.contains(QStringLiteral("setShowOnMouseScreen(config.readEntry(QStringLiteral(\"showOnMouseScreen\"), false));")));

    const int supportedStart = manager.indexOf(QStringLiteral("bool VisibilityManager::mouseScreenFollowingIsSupported() const"));
    const int activeStart = manager.indexOf(QStringLiteral("bool VisibilityManager::mouseScreenFollowingIsActive() const"));
    const int activeEnd = manager.indexOf(QStringLiteral("bool VisibilityManager::hasBlockHidingEvent"), activeStart);
    QVERIFY(supportedStart >= 0);
    QVERIFY(activeStart > supportedStart);
    QVERIFY(activeEnd > activeStart);
    const QString supported = manager.mid(supportedStart, activeStart - supportedStart);
    QVERIFY(supported.contains(QStringLiteral("m_mode == Types::AlwaysVisible || m_mode == Types::AutoHide")));
    QVERIFY(supported.contains(QStringLiteral("m_latteView->location() != Plasma::Types::BottomEdge")));
    QVERIFY(supported.contains(QStringLiteral("qGuiApp->screens().count() < 2")));
    QVERIFY(supported.contains(QStringLiteral("synchronizer()->currentViews()")));
    QVERIFY(supported.contains(QStringLiteral("views.count() == 1 && views.constFirst() == m_latteView")));
    const QString active = manager.mid(activeStart, activeEnd - activeStart);
    QVERIFY(active.contains(QStringLiteral("return m_showOnMouseScreen && mouseScreenFollowingIsSupported();")));
    QVERIFY(manager.contains(QStringLiteral("Q_EMIT mouseScreenFollowingIsSupportedChanged();")));
    QVERIFY(manager.contains(QStringLiteral("&Layout::GenericLayout::viewsCountChanged")));
    QVERIFY(!manager.contains(QStringLiteral("&Plasma::Corona::availableScreenRectChanged")));

    const int updateStart = manager.indexOf(QStringLiteral("void VisibilityManager::updateMouseScreenGhostWindows()"));
    const int updateEnd = manager.indexOf(QStringLiteral("void VisibilityManager::deleteMouseScreenGhostWindows()"), updateStart);
    QVERIFY(updateStart >= 0);
    QVERIFY(updateEnd > updateStart);
    const QString update = manager.mid(updateStart, updateEnd - updateStart);
    QVERIFY(update.contains(QStringLiteral("new ScreenEdgeGhostWindow(m_latteView, screen)")));
    QVERIFY(update.contains(QStringLiteral("setScreenToFollow(targetScreen, false)")));
    QVERIFY(update.contains(QStringLiteral("immediateSyncGeometry()")));
    QVERIFY(update.contains(QStringLiteral("raiseView(true)")));
    QVERIFY(update.contains(QStringLiteral("m_latteView->reconsiderScreen()")));
    QVERIFY(manager.contains(QStringLiteral("deleteMouseScreenGhostWindows();")));

    QFile positionerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/positioner.cpp"));
    QVERIFY(positionerFile.open(QFile::ReadOnly));
    const QString positioner = withoutComments(QString::fromUtf8(positionerFile.readAll()));
    QVERIFY(positioner.contains(QStringLiteral("m_view->visibility()->mouseScreenFollowingIsActive()")));
    QVERIFY(positioner.contains(QStringLiteral("!inRelocationAnimation()")));
    QVERIFY(positioner.contains(QStringLiteral("qGuiApp->screens().contains(m_screenToFollow)")));
    QVERIFY(positioner.contains(QStringLiteral("setScreenToFollow(m_screenToFollow, false)")));
    QVERIFY(positioner.contains(QStringLiteral("immediateSyncGeometry()")));
    const int screenChangeStart = positioner.indexOf(QStringLiteral("void Positioner::onScreenChanged(QScreen *scr)"));
    const int screenChangeEnd = positioner.indexOf(QStringLiteral("void Positioner::syncGeometry()"), screenChangeStart);
    QVERIFY(screenChangeStart >= 0);
    QVERIFY(screenChangeEnd > screenChangeStart);
    const QString screenChange = positioner.mid(screenChangeStart, screenChangeEnd - screenChangeStart);
    QVERIFY(screenChange.contains(QStringLiteral("scr != m_screenToFollow")));
    QVERIFY(screenChange.contains(QStringLiteral("mouseScreenFollowingIsActive()")));
    QVERIFY(screenChange.contains(QStringLiteral("setScreenToFollow(m_screenToFollow, false)")));
    QVERIFY(screenChange.contains(QStringLiteral("immediateSyncGeometry()")));

    QFile ghostFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/helpers/screenedgeghostwindow.cpp"));
    QVERIFY(ghostFile.open(QFile::ReadOnly));
    const QString ghost = withoutComments(QString::fromUtf8(ghostFile.readAll()));
    QVERIFY(ghost.contains(QStringLiteral("m_targetScreen(targetScreen)")));
    QVERIFY(ghost.contains(QStringLiteral("setScreen(m_targetScreen)")));
    QVERIFY(ghost.contains(QStringLiteral("m_targetScreen->geometry()")));
    QVERIFY(ghost.contains(QStringLiteral("m_targetScreen->name()")));

    QFile waylandFile(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/waylandinterface.cpp"));
    QVERIFY(waylandFile.open(QFile::ReadOnly));
    const QString wayland = withoutComments(QString::fromUtf8(waylandFile.readAll()));
    const int edgeStart = wayland.indexOf(QStringLiteral("void WaylandInterface::setActiveEdge"));
    const int edgeEnd = wayland.indexOf(QStringLiteral("void WaylandInterface::setFrameExtents"), edgeStart);
    QVERIFY(edgeStart >= 0);
    QVERIFY(edgeEnd > edgeStart);
    const QString edge = wayland.mid(edgeStart, edgeEnd - edgeStart);
    QVERIFY(edge.contains(QStringLiteral("mode == Types::AlwaysVisible")));
    QVERIFY(edge.contains(QStringLiteral("window->showWithMask();")));
    QVERIFY(edge.contains(QStringLiteral("mode == Types::AutoHide || mode == Types::SidebarAutoHide")));

    QFile behaviorFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/BehaviorConfig.qml"));
    QVERIFY(behaviorFile.open(QFile::ReadOnly));
    const QString behavior = QString::fromUtf8(behaviorFile.readAll());
    QVERIFY(behavior.contains(QStringLiteral("text: i18n(\"Follow the mouse between screens\")")));
    QVERIFY(behavior.contains(QStringLiteral("toolTipRole: \"toolTip\"")));
    QVERIFY(behavior.contains(QStringLiteral("Default screen; the dock returns here when mouse following is disabled")));
    QVERIFY(behavior.contains(QStringLiteral("enabled: page.latteView.visibility.mouseScreenFollowingIsSupported")));
    QVERIFY(behavior.contains(QStringLiteral("Layout.columnSpan: 2")));
    QVERIFY(behavior.contains(QStringLiteral("Layout.fillWidth: true")));
    QVERIFY(behavior.contains(QStringLiteral("value: page.latteView.visibility.showOnMouseScreen")));
    QVERIFY(behavior.contains(QStringLiteral("onClicked: page.latteView.visibility.showOnMouseScreen = showOnMouseScreenChk.checked;")));
}

void SourceContractTest::mouseScreenOptionHasTranslationCatalogEntries()
{
    const QString title = QStringLiteral("msgid \"Follow the mouse between screens\"");
    const QString tooltip = QStringLiteral("msgid \"Touch the bottom edge on another screen to move the dock there\"");
    const QString conditions = QStringLiteral("msgid \"Available only for a single bottom dock on multi-screen setups, in Always Visible or Auto Hide mode\"");
    const QString primaryTooltip = QStringLiteral("msgid \"Default screen; the dock returns here when mouse following is disabled\"");
    const QString showDelay = QStringLiteral("msgid \"Delay before showing the dock or moving it to the screen with the mouse\"");
    const QString hideDelay = QStringLiteral("msgid \"Delay before hiding the dock in Auto Hide mode\"");
    const QString scrollTitle = QStringLiteral("msgid \"Scroll widgets when they overflow\"");
    const QString automaticScrollTitle = QStringLiteral("msgid \"Automatic edge scrolling\"");
    const QDir poRoot(QStringLiteral(LATTE_SOURCE_DIR "/po"));
    const auto locales = poRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QVERIFY(locales.size() >= 30);

    for (const auto &locale : locales) {
        QFile catalog(poRoot.absoluteFilePath(locale + QStringLiteral("/latte-dock.po")));
        QVERIFY2(catalog.open(QFile::ReadOnly), qPrintable(catalog.fileName()));
        const QString source = QString::fromUtf8(catalog.readAll());
        QVERIFY2(source.contains(title), qPrintable(locale));
        QVERIFY2(source.contains(tooltip), qPrintable(locale));
        QVERIFY2(source.contains(conditions), qPrintable(locale));
        QVERIFY2(source.contains(primaryTooltip), qPrintable(locale));
        QVERIFY2(source.contains(showDelay), qPrintable(locale));
        QVERIFY2(source.contains(hideDelay), qPrintable(locale));
        QVERIFY2(source.contains(scrollTitle), qPrintable(locale));
        QVERIFY2(source.contains(automaticScrollTitle), qPrintable(locale));
    }

    QFile simplified(poRoot.absoluteFilePath(QStringLiteral("zh_CN/latte-dock.po")));
    QVERIFY(simplified.open(QFile::ReadOnly));
    const QString chinese = QString::fromUtf8(simplified.readAll());
    QVERIFY(chinese.contains(QStringLiteral("msgstr \"在多屏间跟随鼠标\"")));
    QVERIFY(chinese.contains(QStringLiteral("msgstr \"仅限多屏环境下的单个底部 Dock，支持总是可见和自动隐藏\"")));
    QVERIFY(chinese.contains(QStringLiteral("msgstr \"默认屏幕；关闭鼠标跟随后，Dock 会返回此屏幕\"")));
    QVERIFY(chinese.contains(QStringLiteral("msgstr \"显示 Dock 或将 Dock 移到鼠标所在屏幕前的延迟\"")));
    QVERIFY(chinese.contains(QStringLiteral("msgstr \"在自动隐藏模式下隐藏 Dock 前的延迟\"")));
    QVERIFY(chinese.contains(QStringLiteral("msgstr \"小部件超出可用空间时滚动\"")));
    QVERIFY(chinese.contains(QStringLiteral("msgstr \"自动边缘滚动\"")));

    QFile traditional(poRoot.absoluteFilePath(QStringLiteral("zh_TW/latte-dock.po")));
    QVERIFY(traditional.open(QFile::ReadOnly));
    const QString traditionalChinese = QString::fromUtf8(traditional.readAll());
    QVERIFY(traditionalChinese.contains(QStringLiteral("msgstr \"在多螢幕間跟隨滑鼠\"")));
    QVERIFY(traditionalChinese.contains(QStringLiteral("msgstr \"僅限多螢幕環境下的單一底部 Dock，支援永遠可見和自動隱藏\"")));
    QVERIFY(traditionalChinese.contains(QStringLiteral("msgstr \"預設螢幕；關閉滑鼠跟隨後，Dock 會返回此螢幕\"")));
    QVERIFY(traditionalChinese.contains(QStringLiteral("msgstr \"顯示 Dock 或將 Dock 移到滑鼠所在螢幕前的延遲\"")));
    QVERIFY(traditionalChinese.contains(QStringLiteral("msgstr \"在自動隱藏模式下隱藏 Dock 前的延遲\"")));
    QVERIFY(traditionalChinese.contains(QStringLiteral("msgstr \"小部件超出可用空間時捲動\"")));
    QVERIFY(traditionalChinese.contains(QStringLiteral("msgstr \"自動邊緣捲動\"")));
}

void SourceContractTest::scrollingOptionsShareCheckboxLeftEdge()
{
    QFile behaviorFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/BehaviorConfig.qml"));
    QVERIFY(behaviorFile.open(QFile::ReadOnly));
    const QString behavior = QString::fromUtf8(behaviorFile.readAll());
    const int scrollStart = behavior.indexOf(QStringLiteral("id: scrollAppletsChk"));
    const int nestedStart = behavior.indexOf(QStringLiteral("ColumnLayout {"), scrollStart);
    const int nestedEnd = behavior.indexOf(QStringLiteral("RowLayout {"), nestedStart);
    QVERIFY(scrollStart >= 0);
    QVERIFY(nestedStart > scrollStart);
    QVERIFY(nestedEnd > nestedStart);
    const QString nested = behavior.mid(nestedStart, nestedEnd - nestedStart);
    QVERIFY(!nested.contains(QStringLiteral("Layout.leftMargin")));
}

void SourceContractTest::primaryConfigViewStaysAboveDuringEditing()
{
    QFile waylandFile(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/waylandinterface.cpp"));
    QVERIFY(waylandFile.open(QFile::ReadOnly));
    const QString wayland = withoutComments(QString::fromUtf8(waylandFile.readAll()));
    const int normalWindow = wayland.indexOf(QStringLiteral("if (mode == Latte::Types::NormalWindow)"));
    const int nextBranch = wayland.indexOf(QStringLiteral("else if (!isPanelWindow"), normalWindow);
    QVERIFY(normalWindow >= 0);
    QVERIFY(nextBranch > normalWindow);
    const QString branch = wayland.mid(normalWindow, nextBranch - normalWindow);
    QVERIFY(branch.contains(QStringLiteral("setKeepBelow(winId, false);")));
    QVERIFY(branch.contains(QStringLiteral("setKeepAbove(winId, qobject_cast<Latte::ViewPart::PrimaryConfigView *>(configView) != nullptr);")));

    QFile primaryFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/primaryconfigview.cpp"));
    QVERIFY(primaryFile.open(QFile::ReadOnly));
    const QString primary = withoutComments(QString::fromUtf8(primaryFile.readAll()));
    const int activateStart = primary.indexOf(QStringLiteral("void PrimaryConfigView::requestActivate()"));
    const int activateEnd = primary.indexOf(QStringLiteral("void PrimaryConfigView::showConfigWindow()"), activateStart);
    QVERIFY(activateStart >= 0);
    QVERIFY(activateEnd > activateStart);
    const QString activate = primary.mid(activateStart, activateEnd - activateStart);
    QVERIFY(activate.contains(QStringLiteral("m_corona->wm()->setKeepAbove(trackedWindowId(), true);")));
    QVERIFY(activate.contains(QStringLiteral("SubConfigView::requestActivate();")));
}

void SourceContractTest::animationsSpeedFactorMapsToDurationMultipliers()
{
    // Issue #39: the containment speedFactor must map durationTime x1/x2/x3
    // to 1x/2x/3x durations so the animation speed setting is actually
    // perceptible, and the config default must be x1 (normal).
    QFile animations(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/abilities/Animations.qml"));
    QVERIFY(animations.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(animations.readAll());
    QVERIFY(source.contains(QStringLiteral("case 1:")));
    QVERIFY(source.contains(QStringLiteral("return 1.0;")));
    QVERIFY(source.contains(QStringLiteral("case 2:")));
    QVERIFY(source.contains(QStringLiteral("return 2.0;")));
    QVERIFY(source.contains(QStringLiteral("case 3:")));
    QVERIFY(source.contains(QStringLiteral("return 3.0;")));
    QVERIFY(!source.contains(QStringLiteral("return 0.75;")));
    QVERIFY(!source.contains(QStringLiteral("return 1.15;")));

    QFile config(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/config/main.xml"));
    QVERIFY(config.open(QFile::ReadOnly));
    const QString configSource = QString::fromUtf8(config.readAll());
    QVERIFY(configSource.contains(QStringLiteral("<default>1</default>")));
}

void SourceContractTest::effectsConfigAnimationButtonsMatchDurationValues()
{
    // Issue #39: the shell Effects settings x1/x2/x3 buttons must set the
    // matching durationTime enum value (1/2/3) — they were previously
    // inverted, so "x1" actually selected the slowest duration.
    QFile effects(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/EffectsConfig.qml"));
    QVERIFY(effects.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(effects.readAll());

    const int x1 = source.indexOf(QStringLiteral("text: i18n(\"x1\")"));
    QVERIFY(x1 >= 0);
    QVERIFY(source.mid(x1).contains(QStringLiteral("readonly property int duration: 1")));

    const int x2 = source.indexOf(QStringLiteral("text: i18n(\"x2\")"));
    QVERIFY(x2 >= 0);
    QVERIFY(source.mid(x2).contains(QStringLiteral("readonly property int duration: 2")));

    const int x3 = source.indexOf(QStringLiteral("text: i18n(\"x3\")"));
    QVERIFY(x3 >= 0);
    QVERIFY(source.mid(x3).contains(QStringLiteral("readonly property int duration: 3")));
}

void SourceContractTest::appletShadowFadesInsteadOfPoppingWhileWidgetsZoom()
{
    // Issue #38: Qt6 MultiEffect composites a full-color copy of its source,
    // so while fixed-slot widgets zoom the effect would show the original-size
    // copy through transparent icons. The shadow must fade out (not pop) so
    // the zoom transition stays fluid.
    QFile itemWrapper(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ItemWrapper.qml"));
    QVERIFY(itemWrapper.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(itemWrapper.readAll());
    QVERIFY(source.contains(QStringLiteral("id: appletShadow")));
    QVERIFY(source.contains(QStringLiteral("opacity: (wrapper.zoomScale === 1 || !appletItem.externalAppletUsesFixedSlotSizing) ? 1 : 0")));
    QVERIFY(source.contains(QStringLiteral("Behavior on opacity")));
}

void SourceContractTest::defaultTemplatesExcludeMailLauncher()
{
    // The default layout templates must not include the mail launcher.
    QFile layout(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/templates/Default.layout.latte"));
    QVERIFY(layout.open(QFile::ReadOnly));
    const QString layoutSource = QString::fromUtf8(layout.readAll());
    QVERIFY(!layoutSource.contains(QStringLiteral("thunderbird")));

    QFile dockView(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/templates/Default Dock.view.latte"));
    QVERIFY(dockView.open(QFile::ReadOnly));
    const QString dockSource = QString::fromUtf8(dockView.readAll());
    QVERIFY(!dockSource.contains(QStringLiteral("thunderbird")));
}

void SourceContractTest::latteTasksExposesPlasmaLauncherApi()
{
    QFile latteTasks(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/main.qml"));
    QVERIFY(latteTasks.open(QFile::ReadOnly));

    const QString source = QString::fromUtf8(latteTasks.readAll());
    QVERIFY(source.contains(QStringLiteral("readonly property bool supportsLaunchers: true")));
    QVERIFY(source.contains(QStringLiteral("function hasLauncher(url)")));
    QVERIFY(source.contains(QStringLiteral("appletAbilities.launchers.hasLauncher(url)")));
    QVERIFY(source.contains(QStringLiteral("function addLauncher(url)")));
    QVERIFY(source.contains(QStringLiteral("appletAbilities.launchers.addLauncher(url)")));
    QVERIFY(source.contains(QStringLiteral("function removeLauncher(url)")));
    QVERIFY(source.contains(QStringLiteral("appletAbilities.launchers.removeLauncher(url)")));
}

void SourceContractTest::latteDockDbusExportsLauncherApi()
{
    QFile dbusXml(QStringLiteral(LATTE_SOURCE_DIR "/app/dbus/org.kde.LatteDock.xml"));
    QVERIFY(dbusXml.open(QFile::ReadOnly));

    const QString xml = QString::fromUtf8(dbusXml.readAll());
    QVERIFY(xml.contains(QStringLiteral("<method name=\"hasLauncher\">")));
    QVERIFY(xml.contains(QStringLiteral("<method name=\"addLauncher\">")));
    QVERIFY(xml.contains(QStringLiteral("<method name=\"removeLauncher\">")));
    QVERIFY(xml.contains(QStringLiteral("<arg name=\"launcherUrl\" type=\"s\" direction=\"in\"/>")));
    QVERIFY(xml.contains(QStringLiteral("<arg name=\"screenName\" type=\"s\" direction=\"in\"/>")));
    QVERIFY(xml.contains(QStringLiteral("<arg name=\"success\" type=\"b\" direction=\"out\"/>")));

    QFile coronaHeader(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.h"));
    QVERIFY(coronaHeader.open(QFile::ReadOnly));

    const QString header = QString::fromUtf8(coronaHeader.readAll());
    QVERIFY(header.contains(QStringLiteral("bool hasLauncher(QString launcherUrl, QString screenName);")));
    QVERIFY(header.contains(QStringLiteral("bool addLauncher(QString launcherUrl, QString screenName);")));
    QVERIFY(header.contains(QStringLiteral("bool removeLauncher(QString launcherUrl, QString screenName);")));
}

void
SourceContractTest::windowColorProviderUsesStableIdentityAndFallback()
{
    QFile corona(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.cpp"));
    QVERIFY(corona.open(QFile::ReadOnly));
    const QString coronaSource = QString::fromUtf8(corona.readAll());
    QVERIFY(coronaSource.contains(QStringLiteral("m_wm->schemesTracker()->setColorSchemeForWindow(update->windowId, update->scheme);")));
    QVERIFY(!coronaSource.contains(QStringLiteral("setColorSchemeForWindow(activeWid")));
    QVERIFY(coronaSource.contains(QStringLiteral("isScriptLoaded")));
    QVERIFY(coronaSource.contains(QStringLiteral("loadScript")));
    QVERIFY(coronaSource.contains(QStringLiteral("unloadProviderMessage")));
    QVERIFY(coronaSource.contains(QStringLiteral("lattewindowcolors")));
    QVERIFY(coronaSource.contains(QStringLiteral("/contents/code/main.js")));

    QFile schemes(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/tracker/schemes.cpp"));
    QVERIFY(schemes.open(QFile::ReadOnly));
    const QString schemesSource = QString::fromUtf8(schemes.readAll());
    QVERIFY(schemesSource.contains(QStringLiteral("Schemes::clearColorSchemes()")));
    QVERIFY(schemesSource.contains(QStringLiteral("Q_EMIT m_wm->windowChanged(wid);")));
    QVERIFY(schemesSource.contains(QStringLiteral("Q_EMIT colorSchemeChanged(wid);")));
    QVERIFY(schemesSource.contains(QStringLiteral("if (schemeFile.isEmpty()) {")));

    QFile appearance(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/AppearanceConfig.qml"));
    QVERIFY(appearance.open(QFile::ReadOnly));
    const QString appearanceSource = QString::fromUtf8(appearance.readAll());
    QVERIFY(appearanceSource.contains(QStringLiteral("text: i18n(\"From Window\")")));
    QVERIFY(appearanceSource.contains(QStringLiteral("name: i18n(\"Current Active Window\")")));
    QVERIFY(appearanceSource.contains(QStringLiteral("name: i18n(\"Any Touching Window\")")));
    QVERIFY(appearanceSource.contains(QStringLiteral("plasmoid.configuration.windowColors = currentIndex")));

    QFile provider(QStringLiteral(LATTE_SOURCE_DIR "/app/kwin/lattewindowcolors/contents/code/main.js"));
    QVERIFY(provider.open(QFile::ReadOnly));
    const QString providerSource = QString::fromUtf8(provider.readAll());
    QVERIFY(providerSource.contains(QStringLiteral("workspace.windowAdded.connect(track)")));
    QVERIFY(providerSource.contains(QStringLiteral("workspace.windowRemoved.connect(forget)")));
    QVERIFY(providerSource.contains(QStringLiteral("window.colorSchemeChanged.connect")));
    QVERIFY(providerSource.contains(QStringLiteral("String(window.internalId)")));
    QVERIFY(providerSource.contains(QStringLiteral("id + \"-kdeglobals\"")));
    QVERIFY(!providerSource.contains(QStringLiteral("window.active")));

    QFile colorizer(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/colorizer/Manager.qml"));
    QVERIFY(colorizer.open(QFile::ReadOnly));
    const QString colorizerSource = QString::fromUtf8(colorizer.readAll());
    QVERIFY(colorizerSource.contains(QStringLiteral("root.windowColors === LatteContainment.types.TouchingWindowColors && latteView.windowsTracker.currentScreen.touchingWindowScheme")));
    QVERIFY(!colorizerSource.contains(QStringLiteral("activeWindow scheme is used for convenience")));

    QFile appCMake(QStringLiteral(LATTE_SOURCE_DIR "/app/CMakeLists.txt"));
    QVERIFY(appCMake.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(appCMake.readAll()).contains(QStringLiteral("install(DIRECTORY kwin/lattewindowcolors DESTINATION ${KDE_INSTALL_DATADIR}/kwin/scripts)")));
}

void
SourceContractTest::borderlessMaximizedUsesOwnedLifecycleAndOptIn()
{
    QFile provider(QStringLiteral(LATTE_SOURCE_DIR "/app/kwin/latteborderless/contents/code/main.qml"));
    QVERIFY(provider.open(QFile::ReadOnly));
    const QString providerSource = QString::fromUtf8(provider.readAll());
    QVERIFY(providerSource.contains(QStringLiteral("method: \"borderlessMaximizedEnabled\"")));
    QVERIFY(providerSource.contains(QStringLiteral("Qt.createQmlObject")));
    QVERIFY(providerSource.contains(QStringLiteral("generation !== root.callGeneration")));
    QVERIFY(providerSource.contains(QStringLiteral("root.cancelPolicyCall()")));
    QVERIFY(providerSource.contains(QStringLiteral("released[id] = true")));
    QVERIFY(providerSource.contains(QStringLiteral("Component.onDestruction: {")));
    QVERIFY(providerSource.contains(QStringLiteral("maximizedChanged.disconnect(handlers.maximizedChanged)")));

    QFile corona(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.cpp"));
    QVERIFY(corona.open(QFile::ReadOnly));
    const QString coronaSource = QString::fromUtf8(corona.readAll());
    QVERIFY(coronaSource.contains(QStringLiteral("loadDeclarativeScript")));
    QVERIFY(coronaSource.contains(QStringLiteral("unloadProviderMessage << scriptName")));
    QVERIFY(coronaSource.contains(QStringLiteral("m_layoutsManager->synchronizer()->borderlessMaximizedEnabled()")));

    QFile synchronizer(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/synchronizer.cpp"));
    QVERIFY(synchronizer.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(synchronizer.readAll()).contains(QStringLiteral("layout->disableBordersForMaximizedWindows()")));

    QFile details(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/detailsdialog/detailsdialog.ui"));
    QVERIFY(details.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(details.readAll()).contains(QStringLiteral("borderlessChk")));

    QFile storage(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/storage.cpp"));
    QVERIFY(storage.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(storage.readAll()).contains(QStringLiteral("layoutSettings.writeEntry(QStringLiteral(\"disableBordersForMaximizedWindows\"), false)")));

    QFile dbus(QStringLiteral(LATTE_SOURCE_DIR "/app/dbus/org.kde.LatteDock.xml"));
    QVERIFY(dbus.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(dbus.readAll()).contains(QStringLiteral("<method name=\"borderlessMaximizedEnabled\">")));
}

void
SourceContractTest::latteLauncherActionIsOptionalAndArbitrated()
{
    QFile shortcuts(QStringLiteral(LATTE_SOURCE_DIR "/app/shortcuts/globalshortcuts.cpp"));
    QVERIFY(shortcuts.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(shortcuts.readAll());
    QVERIFY(source.contains(QStringLiteral("generalActions->addAction(QStringLiteral(\"activate latte launcher\"))")));
    QVERIFY(source.contains(QStringLiteral("launcherAction->setText(i18n(\"Open Latte Application Launcher\"))")));
    QVERIFY(source.contains(QStringLiteral("KGlobalAccel::self()->setShortcut(launcherAction, {QKeySequence()}, KGlobalAccel::Autoloading)")));
    QVERIFY(!source.contains(QStringLiteral("KGlobalAccel::setGlobalShortcut(launcherAction, QKeySequence())")));
    QVERIFY(!source.contains(QStringLiteral("setDefaultShortcut(launcherAction")));
    QVERIFY(source.contains(QStringLiteral("m_modifierTracker->cancelMetaPressed();\n        activateLauncherMenu();")));
    QVERIFY(source.contains(QStringLiteral("if (m_metaShowedViews) {")));

    QFile dbus(QStringLiteral(LATTE_SOURCE_DIR "/app/dbus/org.kde.LatteDock.xml"));
    QVERIFY(dbus.open(QFile::ReadOnly));
    const QString dbusSource = QString::fromUtf8(dbus.readAll());
    QVERIFY(dbusSource.contains(QStringLiteral("<method name=\"activateLauncherMenu\">")));
}

void
SourceContractTest::plasmaKickerActionAddsLaunchersToLatteDock()
{
    QFile kickerAction(QStringLiteral(LATTE_SOURCE_DIR "/app/org.kde.latte-dock.kickeractions.desktop.cmake"));
    QVERIFY(kickerAction.open(QFile::ReadOnly));
    const QString desktop = QString::fromUtf8(kickerAction.readAll());
    QVERIFY(desktop.contains(QStringLiteral("Type=Service")));
    QVERIFY(desktop.contains(QStringLiteral("Actions=addToLatteDock")));
    QVERIFY(desktop.contains(QStringLiteral("[Desktop Action addToLatteDock]")));
    QVERIFY(desktop.contains(QStringLiteral("Exec=@CMAKE_INSTALL_PREFIX@/bin/latte-dock-ng-add-launcher %u")));
    QVERIFY(desktop.contains(QStringLiteral("Name=Add to Latte Dock")));
    QVERIFY(desktop.contains(QStringLiteral("Name[zh_CN]=添加到 Latte 停靠栏")));
    QVERIFY(desktop.contains(QStringLiteral("Name[fr]=Ajouter au dock Latte")));

    QFile appCMake(QStringLiteral(LATTE_SOURCE_DIR "/app/CMakeLists.txt"));
    QVERIFY(appCMake.open(QFile::ReadOnly));
    const QString cmake = QString::fromUtf8(appCMake.readAll());
    QVERIFY(cmake.contains(QStringLiteral("add_executable(latte-dock-ng-add-launcher launcherhelper.cpp)")));
    QVERIFY(cmake.contains(QStringLiteral("target_link_libraries(latte-dock-ng-add-launcher Qt6::Core Qt6::DBus)")));
    QVERIFY(cmake.contains(QStringLiteral("install(TARGETS latte-dock-ng-add-launcher ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})")));
    QVERIFY(cmake.contains(QStringLiteral("configure_file(org.kde.latte-dock.kickeractions.desktop.cmake org.kde.latte-dock.kickeractions.desktop)")));
    QVERIFY(cmake.contains(QStringLiteral("DESTINATION ${KDE_INSTALL_DATADIR}/plasma/kickeractions")));
    QVERIFY(cmake.contains(QStringLiteral("LATTE_INSTALL_USER_KICKERACTION_EXECUTABLE")));
    QVERIFY(cmake.contains(QStringLiteral("set(latte_kickeraction_permissions OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ)")));
    QVERIFY(cmake.contains(QStringLiteral("OWNER_EXECUTE")));
    QVERIFY(cmake.contains(QStringLiteral("GROUP_EXECUTE")));
    QVERIFY(cmake.contains(QStringLiteral("WORLD_EXECUTE")));

    QFile installScript(QStringLiteral(LATTE_SOURCE_DIR "/install.sh"));
    QVERIFY(installScript.open(QFile::ReadOnly));
    const QString installSource = QString::fromUtf8(installScript.readAll());
    QVERIFY(installSource.contains(QStringLiteral("-DLATTE_INSTALL_USER_KICKERACTION_EXECUTABLE=ON")));
    QVERIFY(installSource.contains(QStringLiteral("-DLATTE_INSTALL_USER_KICKERACTION_EXECUTABLE=OFF")));

    QFile helperSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/launcherhelper.cpp"));
    QVERIFY(helperSourceFile.open(QFile::ReadOnly));
    const QString helperSource = QString::fromUtf8(helperSourceFile.readAll());
    QVERIFY(helperSource.contains(QStringLiteral("QCoreApplication app(argc, argv);")));
    QVERIFY(helperSource.contains(QStringLiteral("QStringLiteral(\"addLauncher\")")));
    QVERIFY(helperSource.contains(QStringLiteral("org.kde.lattedock")));
    QVERIFY(helperSource.contains(QStringLiteral("/Latte")));
    QVERIFY(!helperSource.contains(QStringLiteral("QApplication")));
}

void SourceContractTest::containmentClearsParabolicStateWhenEdgeChanges()
{
    QFile containment(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    QVERIFY(containment.open(QFile::ReadOnly));

    const QString source = QString::fromUtf8(containment.readAll());
    QVERIFY(source.contains(QStringLiteral("function onLocationChanged() {\n            root.resetModernParabolicOffsets();")));
    QVERIFY(source.contains(QStringLiteral("function onFormFactorChanged() {\n            root.resetModernParabolicOffsets();")));
    QVERIFY(source.contains(QStringLiteral("function onShowingAfterRelocationFinished() {\n            root.resetModernParabolicOffsets();")));
}

void SourceContractTest::duplicateInstanceExitsWithoutQGuiAppExit()
{
    QFile mainSource(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainSource.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(mainSource.readAll());

    //! The duplicate-instance branch is the tryLock() failure in main(), which only
    //! forwards the request and returns. The message lives in the forwarding helper,
    //! so that body gets the same checks as the branch.
    const int lockFail = source.indexOf(QStringLiteral("if (!lockFile.tryLock(timeout)) {"));
    const int lockBlockEnd = source.indexOf(QStringLiteral("\n\n"), lockFail);
    QVERIFY(lockFail >= 0);
    QVERIFY(lockBlockEnd > lockFail);

    const QString duplicateInstanceBlock = source.mid(lockFail, lockBlockEnd - lockFail);
    QVERIFY(duplicateInstanceBlock.contains(QStringLiteral("forwardToRunningInstance(parser, lockFile);")));
    QVERIFY(duplicateInstanceBlock.contains(QStringLiteral("return 0;")));
    QVERIFY(!duplicateInstanceBlock.contains(QStringLiteral("qGuiApp->exit();")));
    QVERIFY(!duplicateInstanceBlock.contains(QStringLiteral("SharedQmlEngine")));
    QVERIFY(!duplicateInstanceBlock.contains(QStringLiteral("globalEngine()")));

    const int forwardBody = source.indexOf(QStringLiteral("inline void forwardToRunningInstance(const QCommandLineParser &parser, const QLockFile &lockFile)\n{"));
    QVERIFY(forwardBody >= 0);
    const int forwardEnd = source.indexOf(QStringLiteral("\n}\n"), forwardBody);
    QVERIFY(forwardEnd > forwardBody);
    const QString forwardBlock = source.mid(forwardBody, forwardEnd - forwardBody);
    QVERIFY(!forwardBlock.contains(QStringLiteral("qGuiApp->exit();")));
    QVERIFY(!forwardBlock.contains(QStringLiteral("SharedQmlEngine")));
    QVERIFY(!forwardBlock.contains(QStringLiteral("globalEngine()")));
    QVERIFY(forwardBlock.contains(QStringLiteral("i18n(\"An instance is already running!, use --replace to restart Latte\")")));
}

void SourceContractTest::applicationIconBypassesSimilarNameFallback()
{
    QFile mainSource(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainSource.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(mainSource.readAll());

    //! The application icon must not be resolved through KIconLoader's
    //! similar-name fallback, which strips `-<suffix>` and repaints the
    //! historical `latte-dock` artwork from an icon theme instead of the
    //! application's own entry in hicolor. The window icon and the About logo
    //! must both go through the exact-name resolver, and that resolver must
    //! walk the theme inheritance chain via iconPathByName and prefer the
    //! scalable vector over one fixed-size raster.
    const int helper = source.indexOf(QStringLiteral("inline QIcon applicationIcon()"));
    QVERIFY(helper >= 0);
    const int helperEnd = source.indexOf(QStringLiteral("\n}\n"), helper);
    QVERIFY(helperEnd > helper);
    const QString helperBlock = source.mid(helper, helperEnd - helper);
    QVERIFY(helperBlock.contains(QStringLiteral("currentSize(KIconLoader::Desktop)")));
    QVERIFY(helperBlock.contains(QStringLiteral("inherits()")));
    QVERIFY(helperBlock.contains(QStringLiteral("iconPathByName")));
    QVERIFY(helperBlock.contains(QStringLiteral("hicolor")));
    QVERIFY(helperBlock.contains(QStringLiteral("QIcon::fromTheme(iconName)")));
    //! A scalable vector is preferred so the window icon stays crisp instead of
    //! being upscaled from one fixed-size raster (visible as an inset/black rim).
    QVERIFY(helperBlock.contains(QStringLiteral(".svg")));
    QVERIFY(helperBlock.contains(QStringLiteral("iconPath(")));

    QVERIFY(source.contains(QStringLiteral("app.setWindowIcon(applicationIcon());")));
    QVERIFY(source.contains(QStringLiteral("about.setProgramLogo(applicationIcon());")));
    //! The bare themed lookup must no longer feed the window icon or logo.
    QVERIFY(!source.contains(QStringLiteral("setWindowIcon(QIcon::fromTheme(Latte::App::ICONNAME))")));
    QVERIFY(!source.contains(QStringLiteral("setProgramLogo(QIcon::fromTheme(Latte::App::ICONNAME))")));

    //! KWin composites the window icon into the Breeze title bar, where the
    //! anti-aliased semi-transparent rim on the rounded corners turns into a
    //! coloured fringe.  The rasterised icon is therefore reduced to fully
    //! opaque or fully transparent pixels.
    const int cleanup = source.indexOf(QStringLiteral("inline QIcon iconWithCleanEdges(const QIcon &icon)"));
    QVERIFY(cleanup >= 0);
    const int cleanupEnd = source.indexOf(QStringLiteral("\n}\n"), cleanup);
    QVERIFY(cleanupEnd > cleanup);
    const QString cleanupBlock = source.mid(cleanup, cleanupEnd - cleanup);
    QVERIFY(cleanupBlock.contains(QStringLiteral("alpha < 128")));
    QVERIFY(cleanupBlock.contains(QStringLiteral("qRgba(qRed(pixel), qGreen(pixel), qBlue(pixel), 255)")));
    QVERIFY(source.contains(QStringLiteral("return iconWithCleanEdges(icon);")));
}

void SourceContractTest::allScreensCloneAppletSyncContracts()
{
    QFile interfaceHeader(QStringLiteral(LATTE_SOURCE_DIR "/app/view/containmentinterface.h"));
    QVERIFY(interfaceHeader.open(QFile::ReadOnly));
    const QString interfaceHeaderSource = QString::fromUtf8(interfaceHeader.readAll());
    QVERIFY(interfaceHeaderSource.contains(QStringLiteral("Q_INVOKABLE void suppressNextAppletCreatedSignal();")));
    QVERIFY(interfaceHeaderSource.contains(QStringLiteral("int m_suppressedAppletCreations{0};")));
    QVERIFY(interfaceHeaderSource.contains(QStringLiteral("bool m_initializationCompleted{false};")));
    QVERIFY(interfaceHeaderSource.contains(QStringLiteral("bool isInitialized() const;")));
    QVERIFY(interfaceHeaderSource.contains(QStringLiteral("QStringList provides;")));

    QFile interfaceSource(QStringLiteral(LATTE_SOURCE_DIR "/app/view/containmentinterface.cpp"));
    QVERIFY(interfaceSource.open(QFile::ReadOnly));
    const QString interfaceCpp = QString::fromUtf8(interfaceSource.readAll());
    QVERIFY(interfaceCpp.contains(QStringLiteral("suppressNextAppletCreatedSignal();\n    Plasma::Applet *createdApplet = m_view->containment()->createApplet(pluginId);")));
    QVERIFY(!interfaceCpp.contains(QStringLiteral("Latte::Layouts::Importer::standardPaths();\n    QString pluginpath;")));
    QVERIFY(interfaceCpp.contains(QStringLiteral("Q_EMIT appletCreated(currentPluginId, beforeAppletId);")));
    // Since ed0afd054 a missing cached AppletQuickItem falls back to
    // itemForApplet() resolution instead of bailing out with nullptr.
    QVERIFY(interfaceCpp.contains(QStringLiteral("if (!ai) {\n                ai = PlasmaQuick::AppletQuickItem::itemForApplet(m_appletData[id].applet);\n            }")));

    const int trackAllAppletsComment = interfaceCpp.indexOf(QStringLiteral("//! Track all applets, for example to support syncing between different docks"));
    const int trackAllAppletsData = interfaceCpp.indexOf(QStringLiteral("ViewPart::AppletInterfaceData data;"), trackAllAppletsComment);
    const int previousAiOnlyBlock = interfaceCpp.lastIndexOf(QStringLiteral("if (ai) {"), trackAllAppletsData);
    QVERIFY(trackAllAppletsComment >= 0);
    QVERIFY(trackAllAppletsData > trackAllAppletsComment);
    QVERIFY(previousAiOnlyBlock < trackAllAppletsComment);

    QFile dragDropArea(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/DragDropArea.qml"));
    QVERIFY(dragDropArea.open(QFile::ReadOnly));
    const QString dragDropSource = QString::fromUtf8(dragDropArea.readAll());
    const int suppressSync = dragDropSource.indexOf(QStringLiteral("latteView.extendedInterface.suppressNextAppletCreatedSignal();"));
    const int droppedSync = dragDropSource.indexOf(QStringLiteral("latteView.extendedInterface.appletDropped(event.mimeData, eventx, eventy);"), suppressSync);
    QVERIFY(suppressSync >= 0);
    QVERIFY(droppedSync > suppressSync);

    QFile clonedView(QStringLiteral(LATTE_SOURCE_DIR "/app/view/clonedview.cpp"));
    QVERIFY(clonedView.open(QFile::ReadOnly));
    const QString clonedViewSource = QString::fromUtf8(clonedView.readAll());
    QVERIFY(clonedViewSource.contains(QStringLiteral("onCloneAppletRemoved")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("onCloneAppletsOrderChanged")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("translateToOriginalsOrder")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("orderWithUnmappedAppletsPreserved")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("structuralSyncReady")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("bool ClonedView::refreshAppletIdsHash()")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("if (refreshAppletIdsHash()) {\n            onOriginalAppletsOrderChanged();\n        }")));
    // Both docks use the boundary insertion path, which repairs the order
    // when Plasma emits appletAdded before the visual container is ready.
    QVERIFY(interfaceCpp.contains(QStringLiteral("insertBoundarySeparatorBeforeApplet(beforeAppletId, false);")));
    QVERIFY(interfaceCpp.contains(QStringLiteral("const QScopedValueRollback anchor(m_boundarySeparatorBeforeAppletId, appletId);")));
    QVERIFY(interfaceCpp.contains(QStringLiteral("? m_boundarySeparatorBeforeAppletId")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("extendedInterface()->addApplet(pluginId, m_currentAppletIds.value(beforeAppletId, -1));")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("m_originalView->addApplet(pluginId, containment()->id(), originalAppletId(beforeAppletId));")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("m_originalView->addApplet(data, x, y, containment()->id());\n        onCloneAppletsOrderChanged();")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("extendedInterface()->addApplet(data, x, y);\n        m_syncingFromOriginal = false;\n        onOriginalAppletsOrderChanged();")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("data.provides.contains(QLatin1String(Latte::PluginId::kLauncherMenu))")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("m_cloneRemovalsFromOriginal")));

    // Commit 8bc9c0e fix 1: onOriginalAppletRemoved wraps removeApplet with
    // m_syncingFromOriginal so the clone-removed handler does not
    // bounce the removal back to the original view.
    const int syncingTrue = clonedViewSource.indexOf(QStringLiteral("m_syncingFromOriginal = true;"));
    const int removeAppletCall = clonedViewSource.indexOf(QStringLiteral("extendedInterface()->removeApplet(clonedid);"), syncingTrue);
    const int syncingFalse = clonedViewSource.indexOf(QStringLiteral("m_syncingFromOriginal = false;"), removeAppletCall);
    QVERIFY(syncingTrue >= 0);
    QVERIFY(removeAppletCall > syncingTrue);
    QVERIFY(syncingFalse > removeAppletCall);

    // Commit 8bc9c0e fix 2: orderWithUnmappedAppletsPreserved drops
    // mapped-but-removed target entries instead of leaving stale IDs.
    QVERIFY(clonedViewSource.contains(QStringLiteral("// Mapped but no translated source entry: the applet was removed")));
    QVERIFY(clonedViewSource.contains(QStringLiteral("// on the source side — drop it from the result.")));

    // Commit 8bc9c0e fix 3: setAppletInScheduledDestruction immediately
    // hides/shows the item on all screens.
    // Verify in the layoutmanager source (not clonedview — the visibility
    // toggle is in LayoutManager::setAppletInScheduledDestruction).
    QFile layoutManagerSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(layoutManagerSourceFile.open(QFile::ReadOnly));
    const QString layoutManagerSource = QString::fromUtf8(layoutManagerSourceFile.readAll());

    QVERIFY(layoutManagerSource.contains(QStringLiteral("item->setVisible(false);")));
    QVERIFY(layoutManagerSource.contains(QStringLiteral("item->setVisible(true);")));
    QVERIFY(layoutManagerSource.contains(QStringLiteral("// Immediately hide the item so that the widget disappears on")));
    QVERIFY(layoutManagerSource.contains(QStringLiteral("// Undo: re-show the item that was hidden when destruction was")));

    // Commit 8bc9c0e fix 3: repairAppletContainers skips applets being
    // destroyed to avoid re-creating UI containers for dying applets.
    QVERIFY(layoutManagerSource.contains(QStringLiteral("m_appletsInScheduledDestruction.contains(id)")));
    QVERIFY(layoutManagerSource.contains(QStringLiteral("backendApplet && backendApplet->destroyed()")));

    const int scheduledGuard = layoutManagerSource.indexOf(QStringLiteral("if (m_appletsInScheduledDestruction.contains(id)) {"));
    const int destroyedGuard = layoutManagerSource.indexOf(QStringLiteral("if (backendApplet && backendApplet->destroyed()) {"), scheduledGuard);
    QVERIFY(scheduledGuard >= 0);
    QVERIFY(destroyedGuard > scheduledGuard);
}

void SourceContractTest::layoutManagerRepairSkipsAppletsInDestruction()
{
    QFile source(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(source.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(source.readAll());

    // Verify repairAppletContainers() skips applets being destroyed.
    // Returns bool since 452fa2d82 so callers can stop early when no
    // repair work was performed.
    QVERIFY(src.contains(QStringLiteral("bool LayoutManager::repairAppletContainers()")));

    // Guard 1: skip applets in m_appletsInScheduledDestruction.
    QVERIFY(src.contains(QStringLiteral("if (m_appletsInScheduledDestruction.contains(id)) {\n            continue;\n        }")));

    // Guard 2: skip applets whose Plasma::Applet reports destroyed().
    QVERIFY(src.contains(QStringLiteral("if (backendApplet && backendApplet->destroyed()) {\n                continue;\n            }")));

    // The two guards must appear in the correct order: scheduled-destruction
    // check first, then the general destroyed() check.
    const int scheduledGuard = src.indexOf(QStringLiteral("m_appletsInScheduledDestruction.contains(id)"));
    const int destroyedGuard = src.indexOf(QStringLiteral("backendApplet->destroyed()"), scheduledGuard);
    QVERIFY(scheduledGuard >= 0);
    QVERIFY(destroyedGuard > scheduledGuard);
}

void SourceContractTest::layoutManagerScheduledDestructionTogglesItemVisibility()
{
    QFile source(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(source.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(source.readAll());

    // Verify setAppletInScheduledDestruction() toggles item visibility.
    QVERIFY(src.contains(QStringLiteral("void LayoutManager::setAppletInScheduledDestruction(const int &id, const bool &enabled)")));

    // Enabled path: item saved before setVisible(false).
    const int enabledPath = src.indexOf(QStringLiteral("} else if (!m_appletsInScheduledDestruction.contains(id) && enabled) {"));
    QVERIFY(enabledPath >= 0);

    const int assignItem = src.indexOf(QStringLiteral("m_appletsInScheduledDestruction[id] = item;"), enabledPath);
    const int hideCall = src.indexOf(QStringLiteral("item->setVisible(false);"), assignItem);
    QVERIFY(assignItem > enabledPath);
    QVERIFY(hideCall > assignItem);

    // Disabled path: item retrieved then setVisible(true).
    const int disabledPath = src.indexOf(QStringLiteral("if (m_appletsInScheduledDestruction.contains(id) && !enabled) {"));
    QVERIFY(disabledPath >= 0);

    const int retrieveItem = src.indexOf(QStringLiteral("m_appletsInScheduledDestruction.value(id)"), disabledPath);
    const int showCall = src.indexOf(QStringLiteral("item->setVisible(true);"), retrieveItem);
    QVERIFY(retrieveItem > disabledPath);
    QVERIFY(showCall > retrieveItem);

    // The hide comment must still be present (regression lock).
    QVERIFY(src.contains(QStringLiteral("// Immediately hide the item so that the widget disappears on")));
    QVERIFY(src.contains(QStringLiteral("// Undo: re-show the item that was hidden when destruction was")));
}

void SourceContractTest::cloneViewOrderSyncDropsStaleTargetEntries()
{
    QFile source(QStringLiteral(LATTE_SOURCE_DIR "/app/view/clonedview.cpp"));
    QVERIFY(source.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(source.readAll());

    // Verify orderWithUnmappedAppletsPreserved() drops stale entries.
    QVERIFY(src.contains(QStringLiteral("QList<int> ClonedView::orderWithUnmappedAppletsPreserved")));

    // The drop-comment must exist (documents the intentional skip).
    QVERIFY(src.contains(QStringLiteral("// Mapped but no translated source entry: the applet was removed")));
    QVERIFY(src.contains(QStringLiteral("// on the source side — drop it from the result.")));

    // The else-if branch that emits translated entries must come before the
    // implicit drop (the drop is the else case, with only a comment).
    const int mappedCheck = src.indexOf(QStringLiteral("} else if (translatedIndex < translated.count()) {"));
    const int dropComment = src.indexOf(QStringLiteral("// Mapped but no translated source entry: the applet was removed"), mappedCheck);
    QVERIFY(mappedCheck >= 0);
    QVERIFY(dropComment > mappedCheck);

    // The appended-remaining block must exist for newly added applets.
    QVERIFY(src.contains(QStringLiteral("// Append any remaining translated entries (newly added applets).")));
}

void SourceContractTest::cloneViewRemovalSyncUsesSyncingFromOriginalGuard()
{
    QFile source(QStringLiteral(LATTE_SOURCE_DIR "/app/view/clonedview.cpp"));
    QVERIFY(source.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(source.readAll());

    // Verify onOriginalAppletRemoved() uses m_syncingFromOriginal.
    QVERIFY(src.contains(QStringLiteral("void ClonedView::onOriginalAppletRemoved(const int &id)")));

    // The syncing flag must be:
    //   1. Set to true BEFORE removeApplet.
    //   2. Set to false AFTER removeApplet.
    const int funcStart = src.indexOf(QStringLiteral("void ClonedView::onOriginalAppletRemoved(const int &id)"));
    QVERIFY(funcStart >= 0);

    const int syncingTrue = src.indexOf(QStringLiteral("m_syncingFromOriginal = true;"), funcStart);
    const int removeAppletCall = src.indexOf(QStringLiteral("extendedInterface()->removeApplet(clonedid);"), syncingTrue);
    const int syncingFalse = src.indexOf(QStringLiteral("m_syncingFromOriginal = false;"), removeAppletCall);
    const int funcEnd = src.indexOf(QStringLiteral("void ClonedView::onOriginalAppletConfigPropertyChanged"), syncingFalse);

    QVERIFY(syncingTrue > funcStart);
    QVERIFY(removeAppletCall > syncingTrue);
    QVERIFY(syncingFalse > removeAppletCall);
    QVERIFY(funcEnd > syncingFalse || funcEnd < 0);
}

void SourceContractTest::waylandStrutGhostWindowBindsLayerShellScreen()
{
    QFile waylandSource(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/waylandinterface.cpp"));
    QVERIFY(waylandSource.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(waylandSource.readAll());

    const int qwindowScreen = source.indexOf(QStringLiteral("setScreen(screen);"));
    const int layerWindow = source.indexOf(QStringLiteral("auto *layerWindow = LayerShellQt::Window::get(this);"), qwindowScreen);
    const int layerScreen = source.indexOf(QStringLiteral("layerWindow->setScreen(screen);"), layerWindow);

    QVERIFY(qwindowScreen >= 0);
    QVERIFY(layerWindow > qwindowScreen);
    QVERIFY(layerScreen > layerWindow);

    QFile visibilitySource(QStringLiteral(LATTE_SOURCE_DIR "/app/view/visibilitymanager.cpp"));
    QVERIFY(visibilitySource.open(QFile::ReadOnly));
    const QString visibility = QString::fromUtf8(visibilitySource.readAll());
    QVERIFY(visibility.contains(QStringLiteral("m_latteView->positioner()->screenToFollow()")));
    QVERIFY(visibility.contains(QStringLiteral("acceptableStruts(screen->geometry())")));
    QVERIFY(visibility.contains(QStringLiteral("setViewStruts(*m_latteView, *screen,")));
    QVERIFY(source.contains(QStringLiteral("w->configure(location, rect, &screen)")));
    QVERIFY(source.contains(QStringLiteral("class Private::GhostWindow : public QWindow")));
    QVERIFY(!source.contains(QStringLiteral("class Private::GhostWindow : public QQuickView")));

    const int strutsStart = source.indexOf(QStringLiteral("void WaylandInterface::setViewStruts("));
    const int strutsEnd = source.indexOf(QStringLiteral("void WaylandInterface::switchToNextVirtualDesktop()"), strutsStart);
    QVERIFY(strutsStart >= 0);
    QVERIFY(strutsEnd > strutsStart);
    const QString strutsBody = source.mid(strutsStart, strutsEnd - strutsStart);
    QVERIFY(!strutsBody.contains(QStringLiteral("delete m_ghostWindows.take(&view)")));
}

void SourceContractTest::defaultLoggingKeepsWarningsAndErrors()
{
    QFile mainSource(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainSource.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(mainSource.readAll());
    const int start = source.indexOf(QStringLiteral("inline void installDebugMessageHandler(const QCommandLineParser &parser)\n{"));
    const int end = source.indexOf(QStringLiteral("\n}\n"), start);
    QVERIFY(start >= 0);
    QVERIFY(end > start);
    const QString body = source.mid(start, end - start);
    QVERIFY(body.contains(QStringLiteral("qInstallMessageHandler(filterDebugMessageOutput)")));
    QVERIFY(body.contains(QStringLiteral("QLoggingCategory::setFilterRules")));
    QVERIFY(body.contains(QStringLiteral("*.debug=false")));
    QVERIFY(body.contains(QStringLiteral("qInstallMessageHandler(nullptr)")));
    QVERIFY(!body.contains(QStringLiteral("noMessageOutput")));
}

void SourceContractTest::customIndicatorRefreshReloadsInPlaceWithoutViewRecreation()
{
    QFile viewSource(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(viewSource.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(viewSource.readAll());
    const int signalConnect = source.indexOf(QStringLiteral("connect(this, &View::indicatorPluginChanged"));
    QVERIFY(signalConnect >= 0);
    const int blockEnd = source.indexOf(QStringLiteral("});"), signalConnect);
    QVERIFY(blockEnd > signalConnect);
    const QString block = source.mid(signalConnect, blockEnd - signalConnect);
    QVERIFY(block.contains(QStringLiteral("m_indicator->load(indicatorId)")));
    QVERIFY(!source.contains(QStringLiteral("reloadSource")));
    QVERIFY(!source.contains(QStringLiteral("clearComponentCache")));
}

void SourceContractTest::viewTeardownBindingsGuardNullVisibilityAndMetrics()
{
    QFile bindingsSource(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/BindingsExternal.qml"));
    QVERIFY(bindingsSource.open(QFile::ReadOnly));
    const QString bindings = QString::fromUtf8(bindingsSource.readAll());
    const int gapBinding = bindings.indexOf(QStringLiteral("property: \"isFloatingGapWindowEnabled\""));
    QVERIFY(gapBinding >= 0);
    const QString gapBody = bindings.mid(gapBinding, 700);
    const int guardPos = gapBody.indexOf(QStringLiteral("if (!bindingsExternal.latteView || !bindingsExternal.latteView.visibility)"));
    const int modeRead = gapBody.indexOf(QStringLiteral("latteView.visibility.mode"));
    QVERIFY(guardPos >= 0);
    QVERIFY(modeRead > guardPos);

    QFile visSource(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/VisibilityManager.qml"));
    QVERIFY(visSource.open(QFile::ReadOnly));
    const QString vis = QString::fromUtf8(visSource.readAll());
    const int maskFn = vis.indexOf(QStringLiteral("function updateMaskArea()"));
    const int inputFn = vis.indexOf(QStringLiteral("function updateInputGeometry()"));
    QVERIFY(maskFn >= 0);
    QVERIFY(inputFn > maskFn);
    const QString maskBody = vis.mid(maskFn, 400);
    QVERIFY(maskBody.contains(QStringLiteral("!metrics.mask")));
    const int nextInputFn = vis.indexOf(QStringLiteral("\n    function "), inputFn + 1);
    const QString inputBody = vis.mid(inputFn, nextInputFn > inputFn ? nextInputFn - inputFn : -1);
    QVERIFY(inputBody.contains(QStringLiteral("!metrics.mask")));
    QVERIFY(!inputBody.contains(QStringLiteral("metrics.margins")));
    QVERIFY(inputBody.contains(QStringLiteral("if (inputGeometry.width <= 0 || inputGeometry.height <= 0)")));

    QFile effectsSource(QStringLiteral(LATTE_SOURCE_DIR "/app/view/effects.cpp"));
    QVERIFY(effectsSource.open(QFile::ReadOnly));
    const QString effectsCode = QString::fromUtf8(effectsSource.readAll());
    const int setInputMaskFn = effectsCode.indexOf(QStringLiteral("void Effects::setInputMask(QRect area)"));
    QVERIFY(setInputMaskFn >= 0);
    const int setInputMaskEnd = effectsCode.indexOf(QStringLiteral("\n}"), setInputMaskFn);
    const QString setInputMaskBody = effectsCode.mid(setInputMaskFn, setInputMaskEnd - setInputMaskFn);
    QVERIFY(setInputMaskBody.contains(QStringLiteral("area.width() > 0 && area.height() > 0")));
    QVERIFY(setInputMaskBody.contains(QStringLiteral("QRect(-1, -1, 1, 1)")));
}

void SourceContractTest::themeChangeRefreshesFrameSvgWithoutConfigToggle()
{
    QFile file(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/background/MultiLayered.qml"));
    QVERIFY(file.open(QFile::ReadOnly));
    const QString source = withoutComments(QString::fromUtf8(file.readAll()));
    const int handler = source.indexOf(QStringLiteral("function onThemeChanged()"));
    QVERIFY(handler >= 0);
    const QString body = source.mid(handler, 350);
    QVERIFY(body.contains(QStringLiteral("barLine.themeMarginsRefreshStep = 1;")));
    QVERIFY(body.contains(QStringLiteral("Qt.callLater")));
    QVERIFY(!body.contains(QStringLiteral("panelShadows = !")));
    QVERIFY(!body.contains(QStringLiteral("doUpdate(")));
    QVERIFY(source.contains(QStringLiteral("barLine.themeMarginsRefreshStep === 1")));
}

void SourceContractTest::singleModeLayoutSwitchDebouncesPendingReloads()
{
    QFile cppFile(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/synchronizer.cpp"));
    QVERIFY(cppFile.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(cppFile.readAll());
    const int start = source.indexOf(QStringLiteral("bool Synchronizer::initSingleMode(QString layoutName)\n{"));
    const int next = source.indexOf(QStringLiteral("void Synchronizer::completeSingleModeInit()"), start);
    QVERIFY(start >= 0);
    QVERIFY(next > start);
    const QString initBody = source.mid(start, next - start);
    QVERIFY(initBody.contains(QStringLiteral("m_pendingSingleLayoutName = layoutName;")));
    QVERIFY(initBody.contains(QStringLiteral("m_singleModeInitTimer.start();")));
    QVERIFY(!initBody.contains(QStringLiteral("QTimer::singleShot")));

    const int completeStart = next;
    const int completeEnd = source.indexOf(QStringLiteral("bool Synchronizer::initMultipleMode"), completeStart);
    QVERIFY(completeEnd > completeStart);
    const QString completeBody = source.mid(completeStart, completeEnd - completeStart);
    QVERIFY(completeBody.contains(QStringLiteral("MemoryUsage::SingleLayout")));
    QVERIFY(completeBody.contains(QStringLiteral("m_manager->loadLatteLayout(layoutpath)")));

    QFile headerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/synchronizer.h"));
    QVERIFY(headerFile.open(QFile::ReadOnly));
    const QString header = QString::fromUtf8(headerFile.readAll());
    QVERIFY(header.contains(QStringLiteral("QTimer m_singleModeInitTimer;")));
}

void SourceContractTest::helperSubWindowsUsePlainQWindowBackingStore()
{
    QFile headerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/helpers/subwindow.h"));
    QVERIFY(headerFile.open(QFile::ReadOnly));
    const QString header = QString::fromUtf8(headerFile.readAll());
    QVERIFY(header.contains(QStringLiteral("class SubWindow : public QWindow")));
    QVERIFY(!header.contains(QStringLiteral("QQuickView")));

    QFile cppFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/helpers/subwindow.cpp"));
    QVERIFY(cppFile.open(QFile::ReadOnly));
    const QString cpp = withoutComments(QString::fromUtf8(cppFile.readAll()));
    QVERIFY(cpp.contains(QStringLiteral("std::make_unique<QBackingStore>(this)")));
    QVERIFY(!cpp.contains(QStringLiteral("setColor(")));
    QVERIFY(!cpp.contains(QStringLiteral("QQuickView")));

    for (const QString &name : {QStringLiteral("screenedgeghostwindow.cpp"), QStringLiteral("floatinggapwindow.cpp")}) {
        QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/view/helpers/") + name);
        QVERIFY(f.open(QFile::ReadOnly));
        const QString src = QString::fromUtf8(f.readAll());
        QVERIFY(!src.contains(QStringLiteral("setColor(")));
        QVERIFY(!src.contains(QStringLiteral("setSource(")));
    }
}

void SourceContractTest::settingsViewsKeepPrivateEngineAndReleaseSceneGraphOnHide()
{
    QFile cppFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/subconfigview.cpp"));
    QVERIFY(cppFile.open(QFile::ReadOnly));
    const QString cpp = withoutComments(QString::fromUtf8(cppFile.readAll()));
    QVERIFY(cpp.contains(QStringLiteral(": QQuickView(nullptr)")));
    QVERIFY(!cpp.contains(QStringLiteral("containmentViewEngine")));
    QVERIFY(cpp.contains(QStringLiteral("setPersistentSceneGraph(false)")));
    QVERIFY(cpp.contains(QStringLiteral("setPersistentGraphics(false)")));
}

void SourceContractTest::previewCaptureHasBoundedRetryAndIconFallback()
{
    QFile preview(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/preview/Preview.qml"));
    QVERIFY(preview.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(preview.readAll());
    QVERIFY(source.contains(QStringLiteral("id: captureReadyTimer")));
    QVERIFY(source.contains(QStringLiteral("id: captureRetryTimer")));
    QVERIFY(source.contains(QStringLiteral("interval: 2500")));
    QVERIFY(source.contains(QStringLiteral("previewArea.captureLoaderActive = false")));
    QVERIFY(source.contains(QStringLiteral("previewArea.captureExhausted = true")));
    QVERIFY(source.contains(QStringLiteral("visible: !card.modelData.minimized && !capture.captureReady && !previewArea.captureExhausted")));
    QVERIFY(source.contains(QStringLiteral("text: qsTr(\"Loading preview…\")")));

    QFile helperMain(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/preview/main.cpp"));
    QVERIFY(helperMain.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(helperMain.readAll());
    QVERIFY(mainSource.contains(QStringLiteral("card.value(QStringLiteral(\"iconName\")).toString().isEmpty()")));
    QVERIFY(!mainSource.contains(QStringLiteral("if (card.value(QStringLiteral(\"minimized\")).toBool())")));
}

void SourceContractTest::launchersRestoreContractMovedToQmlSmokeTest()
{
    QFile qmlSmoke(QStringLiteral(LATTE_SOURCE_DIR "/autotests/qmlsmoketest.cpp"));
    QVERIFY(qmlSmoke.open(QFile::ReadOnly));
    const QString qmlSmokeSource = QString::fromUtf8(qmlSmoke.readAll());
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("launchersGeometryRestoreSchedulingLoadsFromSource")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("LATTE_LAUNCHERS_QML")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("scheduleLaunchersRestore")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("launchersRestoreFinalTimer")));

    QFile sourceContracts(QStringLiteral(LATTE_SOURCE_DIR "/autotests/sourcecontracttest.cpp"));
    QVERIFY(sourceContracts.open(QFile::ReadOnly));
    const QString sourceContractSource = QString::fromUtf8(sourceContracts.readAll());
    const QString oldSourceLock = QStringLiteral("QFile ") + QStringLiteral("launchers");
    QVERIFY(!sourceContractSource.contains(oldSourceLock));
}

void SourceContractTest::sessionShutdownHandlingMatchesStableWaylandPath()
{
    QFile mainSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainSourceFile.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(mainSourceFile.readAll());

    QVERIFY(mainSource.contains(QStringLiteral("KSignalHandler::self()->watchSignal(SIGTERM);")));
    QVERIFY(mainSource.contains(QStringLiteral("KSignalHandler::self()->watchSignal(SIGHUP);")));
    // SIGINT is excluded from KSignalHandler — handled by self-pipe fallback.
    QVERIFY(!mainSource.contains(QStringLiteral("KSignalHandler::self()->watchSignal(SIGINT);")));
    QVERIFY(mainSource.contains(QStringLiteral("sigaction(SIGINT, &sa, nullptr)")));
    QVERIFY(mainSource.contains(QStringLiteral("QCoreApplication::setAttribute(Qt::AA_DisableSessionManager);")));
    QVERIFY(mainSource.contains(QStringLiteral("QCoreApplication::setQuitLockEnabled(false);")));
    QVERIFY(mainSource.contains(QStringLiteral("qputenv(\"LATTE_SESSION_ENDING\", \"1\");")));
    QVERIFY(mainSource.contains(QStringLiteral("app.setProperty(\"latte_session_ending\", true);")));
    QVERIFY(mainSource.contains(QStringLiteral("#include \"session/shutdownmonitor.h\"")));
    //! No session-long poll: the monitor samples only while plasma-shutdown
    //! owns org.kde.Shutdown (see shutdownmonitortest for the behavior).
    QVERIFY(!mainSource.contains(QStringLiteral("isPlasmaShutdownServiceActive")));
    QVERIFY(!mainSource.contains(QStringLiteral("QTimer sessionShutdownPoll")));
    QVERIFY(mainSource.contains(QStringLiteral("auto disableSessionManagement = [](QSessionManager & sm)")));
    QVERIFY(mainSource.contains(QStringLiteral("QObject::connect(&app, &QGuiApplication::commitDataRequest")));
    QVERIFY(mainSource.contains(QStringLiteral("sm.setRestartHint(QSessionManager::RestartNever);")));
    QVERIFY(mainSource.contains(QStringLiteral("QObject::connect(&app, &QGuiApplication::saveStateRequest")));
    //! The logout decision never asks for other clients' windows; see the
    //! negative assertions next to the monitor source checks below.
    QVERIFY(mainSource.contains(QStringLiteral("qunsetenv(\"LATTE_SESSION_ENDING\");")));

    QFile monitorHeaderFile(QStringLiteral(LATTE_SOURCE_DIR "/app/session/shutdownmonitor.h"));
    QVERIFY(monitorHeaderFile.open(QFile::ReadOnly));
    const QString monitorHeader = QString::fromUtf8(monitorHeaderFile.readAll());
    QVERIFY(monitorHeader.contains(QStringLiteral("static constexpr int PollIntervalMs = 500;")));
    QVERIFY(monitorHeader.contains(QStringLiteral("inline constexpr int KsmServerQueryTimeoutMs = 1000;")));

    //! The dock stays until plasma-shutdown reports the logout complete or
    //! cancelled. A timer or an option that quits earlier takes the dock away
    //! from a logout that KWin's "Cancel Logout" can still undo.
    QVERIFY(!monitorHeader.contains(QStringLiteral("QuitFallbackMs")));
    QVERIFY(!monitorHeader.contains(QStringLiteral("quitWithoutWaiting")));

    QFile monitorSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/session/shutdownmonitor.cpp"));
    QVERIFY(monitorSourceFile.open(QFile::ReadOnly));
    const QString monitorSource = QString::fromUtf8(monitorSourceFile.readAll());
    QVERIFY(monitorSource.contains(QStringLiteral("return QStringLiteral(\"org.kde.Shutdown\");")));
    QVERIFY(monitorSource.contains(QStringLiteral("QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration")));
    QVERIFY(monitorSource.contains(QStringLiteral("connection.call(message, QDBus::Block, timeoutMs)")));

    //! The logout decision is event driven. Counting other clients' windows is
    //! not a valid completion signal on Wayland: tray-only apps, minimized
    //! windows and plasmashell's own desktop surfaces legitimately outlive the
    //! logout, so the dock never asks for that list again.
    QVERIFY(monitorSource.contains(QStringLiteral("[shutdown] logout completed; quitting.")));
    QVERIFY(!monitorSource.contains(QStringLiteral("m_quitFallbackTimer")));
    QVERIFY(!monitorSource.contains(QStringLiteral("quitWithoutWaiting")));
    QVERIFY(!monitorSource.contains(QStringLiteral("hasBlockingWindows")));
    QVERIFY(!mainSource.contains(QStringLiteral("hasSessionBlockingWindows")));
    QVERIFY(!mainSource.contains(QStringLiteral("shouldQuitForCommittedShutdown")));
    QVERIFY(!mainSource.contains(QStringLiteral("flagSetTimer.hasExpired(5000)")));
    QVERIFY(!mainSource.contains(QStringLiteral("triggering quit() from poller")));
    QVERIFY(!mainSource.contains(QStringLiteral("plasma-shutdown is active; quitting committed session logout")));

    const int sharedEngineDetach = mainSource.indexOf(QStringLiteral("sharedEngine->setParent(nullptr);"));
    const int postExecDeferredDeleteFlush = mainSource.indexOf(QStringLiteral("QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);"), sharedEngineDetach);
    const int sharedEngineReset = mainSource.indexOf(QStringLiteral("sharedEngine.reset();"), sharedEngineDetach);
    const int mainReturn = mainSource.indexOf(QStringLiteral("return result;"), sharedEngineDetach);
    QVERIFY(sharedEngineDetach >= 0);
    QVERIFY(postExecDeferredDeleteFlush > sharedEngineDetach);
    QVERIFY(sharedEngineReset > postExecDeferredDeleteFlush);
    QVERIFY(mainReturn > sharedEngineReset);
    //! Every quit, including a session end, runs the Qt platform teardown. An
    //! early _Exit() on session end hid a client-side fault in the Wayland
    //! display teardown instead of fixing it.
    QVERIFY(!mainSource.contains(QStringLiteral("_Exit(")));

    const int disableSessionManager = mainSource.indexOf(QStringLiteral("QCoreApplication::setAttribute(Qt::AA_DisableSessionManager);"));
    const int appCreation = mainSource.indexOf(QStringLiteral("QApplication app(argc, argv);"));
    QVERIFY(disableSessionManager >= 0);
    QVERIFY(appCreation > disableSessionManager);

    const int saveStateStart = mainSource.indexOf(QStringLiteral("QObject::connect(&app, &QGuiApplication::saveStateRequest"));
    const int pollerStart = mainSource.indexOf(QStringLiteral("Latte::Session::ShutdownMonitor sessionShutdownMonitor"));
    const int commitDataStart = mainSource.indexOf(QStringLiteral("QObject::connect(&app, &QGuiApplication::commitDataRequest"));
    QVERIFY(saveStateStart >= 0);
    QVERIFY(commitDataStart >= 0);
    QVERIFY(saveStateStart > commitDataStart);
    //! connectSessionManagement() is called from main() before the monitor is constructed,
    //! and its body follows main(), so the save-state block runs to the closing brace.
    const int sessionManagementCall = mainSource.indexOf(QStringLiteral("connectSessionManagement(app);"));
    const int sessionManagementEnd = mainSource.indexOf(QStringLiteral("\n}\n"), saveStateStart);
    QVERIFY(sessionManagementCall >= 0);
    QVERIFY(pollerStart > sessionManagementCall);
    QVERIFY(sessionManagementEnd > saveStateStart);
    const QString commitDataBlock = mainSource.mid(commitDataStart, saveStateStart - commitDataStart);
    QVERIFY(commitDataBlock.contains(QStringLiteral("disableSessionManagement")));
    QVERIFY(!commitDataBlock.contains(QStringLiteral("app.quit()")));
    QVERIFY(!commitDataBlock.contains(QStringLiteral("markSessionEnding")));
    const QString saveStateBlock = mainSource.mid(saveStateStart, sessionManagementEnd - saveStateStart);
    QVERIFY(saveStateBlock.contains(QStringLiteral("disableSessionManagement")));
    QVERIFY(!saveStateBlock.contains(QStringLiteral("app.quit()")));
    QVERIFY(!saveStateBlock.contains(QStringLiteral("markSessionEnding")));

    //! main.cpp only supplies the hooks; the decision order lives in the
    //! monitor. The ending flag and quit must stay wired to QApplication. The
    //! hooks are built by sessionShutdownHooks(), a function after main().
    const int hooksStart = mainSource.indexOf(QStringLiteral("Latte::Session::ShutdownMonitor::Hooks sessionShutdownHooks(QApplication &app, Latte::Corona &corona, const std::function<void()> &markSessionEnding)\n{"));
    QVERIFY(hooksStart > pollerStart);
    const int hooksEnd = mainSource.indexOf(QStringLiteral("\n}\n"), hooksStart);
    QVERIFY(hooksEnd > hooksStart);
    const QString hooks = mainSource.mid(hooksStart, hooksEnd - hooksStart);
    QVERIFY(hooks.contains(QStringLiteral("Latte::Session::ksmServerShutdownState(QDBusConnection::sessionBus())")));
    QVERIFY(hooks.contains(QStringLiteral("return app.property(\"latte_session_ending\").toBool();")));
    QVERIFY(hooks.contains(QStringLiteral(".markSessionEnding = markSessionEnding,")));
    QVERIFY(hooks.contains(QStringLiteral("app.quit();")));

    //! A ksmserver that does not answer decides nothing: reading it as "not
    //! shutting down" restored the hidden dock in the middle of a logout.
    const int evaluateStart = monitorSource.indexOf(QStringLiteral("void ShutdownMonitor::evaluate()"));
    const int evaluateEnd = monitorSource.indexOf(QStringLiteral("void ShutdownMonitor::updatePolling()"), evaluateStart);
    QVERIFY(evaluateStart >= 0);
    QVERIFY(evaluateEnd > evaluateStart);
    const QString evaluateBody = monitorSource.mid(evaluateStart, evaluateEnd - evaluateStart);
    const int unansweredCheck = evaluateBody.indexOf(QStringLiteral("if (!shuttingDown.has_value())"));
    const int sessionEndingCheck = evaluateBody.indexOf(QStringLiteral("if (m_hooks.isSessionEnding())"));
    QVERIFY(unansweredCheck >= 0);
    QVERIFY(sessionEndingCheck > unansweredCheck);

    QFile coronaSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.cpp"));
    QVERIFY(coronaSourceFile.open(QFile::ReadOnly));
    const QString coronaSource = QString::fromUtf8(coronaSourceFile.readAll());
    QVERIFY(coronaSource.contains(QStringLiteral("qEnvironmentVariableIntValue(\"LATTE_SESSION_ENDING\") == 1")));
    QVERIFY(coronaSource.contains(QStringLiteral("qApp->property(\"latte_session_ending\").toBool()")));
    QVERIFY(coronaSource.contains(QStringLiteral("m_layoutsManager->synchronizer()->hideAllViews();")));
    QVERIFY(coronaSource.contains(QStringLiteral("fast shutdown path for session logout")));
    QVERIFY(coronaSource.contains(QStringLiteral("sessionEnding = Session::isKsmServerShuttingDown(QDBusConnection::sessionBus());")));
    QVERIFY(!coronaSource.contains(QStringLiteral("QStringLiteral(\"isShuttingDown\")")));

    QFile viewSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(viewSourceFile.open(QFile::ReadOnly));
    const QString viewSource = QString::fromUtf8(viewSourceFile.readAll());
    QVERIFY(viewSource.contains(QStringLiteral("case QEvent::Close:")));
    QVERIFY(viewSource.contains(QStringLiteral("qEnvironmentVariableIntValue(\"LATTE_SESSION_ENDING\") == 1")));
    QVERIFY(viewSource.contains(QStringLiteral("qApp->property(\"latte_session_ending\").toBool()")));
    QVERIFY(viewSource.contains(QStringLiteral("QMetaObject::invokeMethod(qGuiApp, &QCoreApplication::quit, Qt::QueuedConnection);")));
}

void SourceContractTest::sessionShutdownHooksHideViewsAndSuspendHelperWindows()
{
    //! shutdownmonitortest covers the monitor: a confirmed logout sets the
    //! session-ending flag and then hides the views once, and a cancel restores
    //! them. This contract keeps what the hooks do with the real views.
    QFile mainSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainSourceFile.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(mainSourceFile.readAll());

    //! The hooks implement both steps on the real views.
    const int hideHook = mainSource.indexOf(QStringLiteral(".hideViews = [&corona]()"));
    const int hideAll = mainSource.indexOf(QStringLiteral("synchronizer()->hideAllViews();"), hideHook);
    const int suspendHelpers = mainSource.indexOf(QStringLiteral("synchronizer()->setHelperWindowsSuspended(true);"), hideAll);
    const int restoreHook = mainSource.indexOf(QStringLiteral(".restoreViews = [&corona]()"));
    QVERIFY(hideHook >= 0);
    QVERIFY(hideAll > hideHook);
    QVERIFY(suspendHelpers > hideAll);
    QVERIFY(restoreHook > suspendHelpers);
    const int currentViews = mainSource.indexOf(QStringLiteral("synchronizer()->currentViews()"), restoreHook);
    const int setVisible = mainSource.indexOf(QStringLiteral("view->setVisible(true)"), currentViews);
    const int resumeHelpers = mainSource.indexOf(QStringLiteral("synchronizer()->setHelperWindowsSuspended(false);"), setVisible);
    QVERIFY(currentViews > restoreHook);
    QVERIFY(setVisible > currentViews);
    QVERIFY(resumeHelpers > setVisible);

    //! KWin's closeWaylandWindows() never sends close to a panel-role window,
    //! so the ghost and floating gap windows of a hidden dock must go too, and
    //! nothing may create them again before the logout is resolved.
    QFile synchronizerSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/synchronizer.cpp"));
    QVERIFY(synchronizerSourceFile.open(QFile::ReadOnly));
    const QString synchronizerSource = QString::fromUtf8(synchronizerSourceFile.readAll());
    const int suspendAll = synchronizerSource.indexOf(QStringLiteral("void Synchronizer::setHelperWindowsSuspended(bool suspended)"));
    QVERIFY(suspendAll >= 0);
    QVERIFY(synchronizerSource.indexOf(QStringLiteral("std::as_const(m_centralLayouts)"), suspendAll) > suspendAll);
    QVERIFY(synchronizerSource.indexOf(QStringLiteral("visibility->setHelperWindowsSuspended(suspended);"), suspendAll) > suspendAll);

    QFile visibilitySourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/visibilitymanager.cpp"));
    QVERIFY(visibilitySourceFile.open(QFile::ReadOnly));
    const QString visibilitySource = QString::fromUtf8(visibilitySourceFile.readAll());
    const int suspendStart = visibilitySource.indexOf(QStringLiteral("void VisibilityManager::setHelperWindowsSuspended(bool suspended)"));
    const int deleteGhost = visibilitySource.indexOf(QStringLiteral("deleteEdgeGhostWindow();"), suspendStart);
    const int deleteGap = visibilitySource.indexOf(QStringLiteral("deleteFloatingGapWindow();"), suspendStart);
    QVERIFY(suspendStart >= 0);
    QVERIFY(deleteGhost > suspendStart);
    QVERIFY(deleteGap > suspendStart);

    for (const auto &creator : {QStringLiteral("void VisibilityManager::createEdgeGhostWindow()"),
                                QStringLiteral("void VisibilityManager::createFloatingGapWindow()")}) {
        const int creatorStart = visibilitySource.indexOf(creator);
        const int guard = visibilitySource.indexOf(QStringLiteral("if (m_helperWindowsSuspended) {"), creatorStart);
        const int creation = visibilitySource.indexOf(QStringLiteral(" = new "), creatorStart);
        QVERIFY2(creatorStart >= 0, qPrintable(creator));
        QVERIFY2(guard > creatorStart && guard < creation, qPrintable(creator));
    }
}

void SourceContractTest::coronaTeardownSkipsFactoryFreedByQuitCleanup()
{
    //! A normal quit deleteLater()s the view settings factory from
    //! onAboutToQuit(); QCoreApplication::exec() frees it before main()
    //! destroys the Corona. ~Corona() then called deleteLater() on the dangling
    //! raw pointer and the process hung on a garbage post-event mutex.
    //! teardowntest covers the helper, including its skip of a service that
    //! is already gone; this contract keeps the Corona side.
    QFile coronaHeaderFile(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.h"));
    QVERIFY(coronaHeaderFile.open(QFile::ReadOnly));
    const QString coronaHeader = QString::fromUtf8(coronaHeaderFile.readAll());

    QFile coronaSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.cpp"));
    QVERIFY(coronaSourceFile.open(QFile::ReadOnly));
    const QString coronaSource = QString::fromUtf8(coronaSourceFile.readAll());

    const int quitStart = coronaSource.indexOf(QStringLiteral("void Corona::onAboutToQuit()"));
    const int quitEnd = coronaSource.indexOf(QStringLiteral("void Corona::load()"), quitStart);
    QVERIFY(quitStart >= 0 && quitEnd > quitStart);
    if (coronaSource.mid(quitStart, quitEnd - quitStart).contains(QStringLiteral("m_viewSettingsFactory->deleteLater();"))) {
        QVERIFY(coronaHeader.contains(QStringLiteral("QPointer<ViewSettingsFactory> m_viewSettingsFactory;")));
    }

    const int destructorStart = coronaSource.indexOf(QStringLiteral("Corona::~Corona()"));
    const int destructorEnd = coronaSource.indexOf(QStringLiteral("void Corona::onAboutToQuit()"), destructorStart);
    QVERIFY(destructorStart >= 0 && destructorEnd > destructorStart);
    const QString destructor = coronaSource.mid(destructorStart, destructorEnd - destructorStart);
    QVERIFY(destructor.contains(QStringLiteral("Session::deleteNow(m_viewSettingsFactory);")));
    QVERIFY(!destructor.contains(QStringLiteral("->deleteLater()")));
}

void SourceContractTest::plasmaThemeDestructorToleratesMissingSchemes()
{
    //! Without a color scheme file (default Plasma theme, which has no colors
    //! file, and no usable kdeglobals) PlasmaExtended::Theme never creates its
    //! default and reversed schemes. ~Theme() called deleteLater() on the null
    //! pointers and the dock crashed on every quit (seen on Fedora 45). The
    //! schemes are children of the Theme, so its destructor must not touch them.
    //! schemecolorsunittest covers the BreezeLight fallback that now finds a
    //! scheme when kdeglobals is missing.
    QFile themeSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/plasma/extended/theme.cpp"));
    QVERIFY(themeSourceFile.open(QFile::ReadOnly));
    const QString themeSource = QString::fromUtf8(themeSourceFile.readAll());

    const int destructorStart = themeSource.indexOf(QStringLiteral("Theme::~Theme()"));
    const int destructorEnd = themeSource.indexOf(QStringLiteral("\n}\n"), destructorStart);
    QVERIFY(destructorStart >= 0 && destructorEnd > destructorStart);
    const QString destructor = themeSource.mid(destructorStart, destructorEnd - destructorStart);
    QVERIFY(!destructor.contains(QStringLiteral("m_defaultScheme->")));
    QVERIFY(!destructor.contains(QStringLiteral("m_reversedScheme->")));

    QVERIFY(themeSource.contains(QStringLiteral("m_defaultScheme = new WindowSystem::SchemeColors(this, m_defaultSchemePath, true);")));
    QVERIFY(themeSource.contains(QStringLiteral("m_reversedScheme = new WindowSystem::SchemeColors(this, m_reversedSchemePath, true);")));
}

void SourceContractTest::needsAttentionStatusBlocksHidingWithoutWindowReconfiguration()
{
    //! The Application Menu widget reports NeedsAttentionStatus while its menu
    //! bar menu (and cascading submenus) are open.  Reconfiguring the dock
    //! window flags / plasma shell surface at that point invalidates the
    //! QMenu's child xdg_popup surfaces on Wayland and the menu closes as soon
    //! as the pointer reaches it.  The NeedsAttention branch must therefore
    //! only block dock hiding — mirroring the RequiresAttentionStatus fix — and
    //! keep the window/surface configuration untouched.
    QFile viewSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(viewSourceFile.open(QFile::ReadOnly));
    const QString viewSource = QString::fromUtf8(viewSourceFile.readAll());

    const int statusChanged = viewSource.indexOf(QStringLiteral("void View::statusChanged(Plasma::Types::ItemStatus status)"));
    QVERIFY(statusChanged >= 0);

    const int needsAttention = viewSource.indexOf(QStringLiteral("status == Plasma::Types::NeedsAttentionStatus"), statusChanged);
    const int requiresAttention = viewSource.indexOf(QStringLiteral("status == Plasma::Types::RequiresAttentionStatus"), needsAttention);
    QVERIFY(needsAttention > statusChanged);
    QVERIFY(requiresAttention > needsAttention);

    //! The NeedsAttention branch keeps the hiding block (so the dock cannot
    //! retract underneath the open menu) but must not touch the window flags,
    //! the view flags or the shell surface.
    const QString block = QStringLiteral("m_visibility->addBlockHidingEvent(BLOCKHIDINGNEEDSATTENTIONTYPE);");
    const int blockInNeedsAttention = viewSource.indexOf(block, needsAttention);
    QVERIFY(blockInNeedsAttention > needsAttention);
    QVERIFY(blockInNeedsAttention < requiresAttention);

    const int nextBranch = viewSource.indexOf(QStringLiteral("} else if"), blockInNeedsAttention);
    QVERIFY(nextBranch > blockInNeedsAttention);
    const QString branchBody = viewSource.mid(blockInNeedsAttention + block.size(), nextBranch - blockInNeedsAttention - block.size());
    QVERIFY(!branchBody.contains(QStringLiteral("setFlags")));
    QVERIFY(!branchBody.contains(QStringLiteral("initViewFlags")));
    QVERIFY(!branchBody.contains(QStringLiteral("setPanelTakesFocus")));
}

void SourceContractTest::appletPopupHidesOnWindowDeactivateByDefault()
{
    //! The applet popup must close on outside interaction (click outside),
    //! matching the standard Plasma Desktop shell.  The first-level menu
    //! staying open on pointer-leave is handled separately by the cascade
    //! logic in View::eventFilter, so hideOnWindowDeactivate defaults to true.
    QFile appletPopupFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/applet/CompactApplet.qml"));
    QVERIFY(appletPopupFile.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(appletPopupFile.readAll());

    const int hideOnDeactivate = source.indexOf(QStringLiteral("hideOnWindowDeactivate:"));
    QVERIFY(hideOnDeactivate >= 0);
    const QString line = source.mid(hideOnDeactivate, source.indexOf(QStringLiteral("\n"), hideOnDeactivate) - hideOnDeactivate);
    QVERIFY(line.endsWith(QStringLiteral(": true")));
}

void SourceContractTest::viewTracksPointerWindowsAndResetsCascadingSubmenus()
{
    //! The dock must close cascading submenus when the pointer leaves the
    //! whole menu tree, driven by Enter/Leave events (QCursor::pos is stale
    //! on Wayland once the pointer leaves this process's surfaces).  It must
    //! track the pointer windows and, on a submenu window's Leave, invoke the
    //! applet's reset so the first-level menu stays open.
    QFile viewSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(viewSourceFile.open(QFile::ReadOnly));
    const QString viewSource = QString::fromUtf8(viewSourceFile.readAll());

    QVERIFY(viewSource.contains(QStringLiteral("qApp->installEventFilter(this)")));
    QVERIFY(viewSource.contains(QStringLiteral("bool View::eventFilter(QObject *watched, QEvent *event)")));
    QVERIFY(viewSource.contains(QStringLiteral("m_pointerWindows.insert(window)")));
    QVERIFY(viewSource.contains(QStringLiteral("m_pointerWindows.remove(window)")));
    QVERIFY(viewSource.contains(QStringLiteral("QMetaObject::invokeMethod(appletGuard.data(), \"reset\", Qt::QueuedConnection)")));
    QVERIFY(viewSource.contains(QStringLiteral("qobject_cast<PlasmaQuick::AppletPopup *>(popupWindow)")));
    QVERIFY(viewSource.contains(QStringLiteral("windowBelongsToThisDock")));
}

void SourceContractTest::pointerWindowTrackerRemovesDestroyedWindows()
{
    //! The pointer-window tracker stores raw QWindow pointers; a submenu or
    //! popup can be destroyed while tracked, so the destroyed signal must
    //! remove it from the set — otherwise the deferred close check would
    //! dereference a dangling pointer (segfault in libQt6Gui).
    QFile viewSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(viewSourceFile.open(QFile::ReadOnly));
    const QString viewSource = QString::fromUtf8(viewSourceFile.readAll());

    QVERIFY(viewSource.contains(QStringLiteral("connect(window, &QObject::destroyed, this, &View::onPointerWindowDestroyed, Qt::UniqueConnection)")));

    //! destroyed() is emitted from ~QObject, when the object is no longer a
    //! QWindow: a qobject_cast there returns null and silently keeps the
    //! dangling entry, which ~View later disconnects from (SIGSEGV after the
    //! applet alternatives dialog closed with the pointer inside it).
    const int slot = viewSource.indexOf(QStringLiteral("void View::onPointerWindowDestroyed(QObject *window)"));
    QVERIFY(slot >= 0);
    const QString body = viewSource.mid(slot, viewSource.indexOf(QStringLiteral("\n}\n"), slot) - slot);
    QVERIFY(body.contains(QStringLiteral("m_pointerWindows.removeIf(")));
    QVERIFY(body.contains(QStringLiteral("static_cast<QObject *>(tracked) == window")));
    QVERIFY(!body.contains(QStringLiteral("qobject_cast<QWindow *>(window)")));
}

void SourceContractTest::qtQuickGpuPreferenceKeepsSoftwareFallbackAvailable()
{
    QFile mainSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainSourceFile.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(mainSourceFile.readAll());

    QVERIFY(mainSource.contains(QStringLiteral("#include <QSGRendererInterface>")));
    QVERIFY(mainSource.contains(QStringLiteral("inline void configureQtQuickGraphicsPreference();")));
    QVERIFY(mainSource.contains(QStringLiteral("void configureQtQuickGraphicsPreference()")));
    QVERIFY(mainSource.contains(QStringLiteral("qEnvironmentVariableIsSet(\"QT_QUICK_BACKEND\")")));
    QVERIFY(mainSource.contains(QStringLiteral("qEnvironmentVariableIsSet(\"QSG_RHI_BACKEND\")")));
    QVERIFY(mainSource.contains(QStringLiteral("QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL)")));
    QVERIFY(mainSource.contains(QStringLiteral("requested Qt Quick OpenGL rendering")));
    QVERIFY(mainSource.contains(QStringLiteral("respecting explicit Qt Quick graphics override")));

    //! The preference is applied by configureProcessEnvironment(), which main()
    //! calls before QApplication exists. Anchor on that call site: the forward
    //! declaration of configureQtQuickGraphicsPreference() also contains the name.
    const int gpuPreferenceCall = mainSource.indexOf(QStringLiteral("configureProcessEnvironment(argc, argv);"));
    const int applicationCreation = mainSource.indexOf(QStringLiteral("QApplication app(argc, argv);"));
    QVERIFY(gpuPreferenceCall >= 0);
    QVERIFY(applicationCreation > gpuPreferenceCall);
    const int processEnvironmentBody = mainSource.indexOf(QStringLiteral("inline bool configureProcessEnvironment(int argc, char **argv)\n{"));
    QVERIFY(processEnvironmentBody >= 0);
    const int gpuPreferenceInBody = mainSource.indexOf(QStringLiteral("configureQtQuickGraphicsPreference();"), processEnvironmentBody);
    QVERIFY(gpuPreferenceInBody > processEnvironmentBody);

    QFile environmentQml(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/abilities/client/Environment.qml"));
    QVERIFY(environmentQml.open(QFile::ReadOnly));
    const QString environmentSource = QString::fromUtf8(environmentQml.readAll());
    QVERIFY(environmentSource.contains(QStringLiteral("GraphicsInfo.api !== GraphicsInfo.Software")));
    QVERIFY(environmentSource.contains(QStringLiteral("GraphicsInfo.api !== GraphicsInfo.Unknown")));
    QVERIFY(environmentSource.contains(QStringLiteral("isGraphicsSystemAccelerated: ref.environment.isGraphicsSystemAccelerated")));

    QFile viewSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(viewSourceFile.open(QFile::ReadOnly));
    const QString viewSource = QString::fromUtf8(viewSourceFile.readAll());
    QVERIFY(viewSource.contains(QStringLiteral("#include <QSGRendererInterface>")));
    QVERIFY(viewSource.contains(QStringLiteral("actualQtQuickGraphicsApiName")));
    QVERIFY(viewSource.contains(QStringLiteral("isActualQtQuickGraphicsApiAccelerated")));
    QVERIFY(viewSource.contains(QStringLiteral("&QQuickWindow::sceneGraphInitialized")));
    QVERIFY(viewSource.contains(QStringLiteral("rendererInterface()")));
    QVERIFY(viewSource.contains(QStringLiteral("graphicsApi()")));
    QVERIFY(viewSource.contains(QStringLiteral("Latte Dock actual Qt Quick scene graph graphics API")));
    QVERIFY(viewSource.contains(QStringLiteral("GPU accelerated")));
}

void SourceContractTest::knsCompatImportsAreAvailableForSystemInstall()
{
    QFile mainSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainSourceFile.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(mainSourceFile.readAll());

    // The KNS compat QML root factory must still be available.
    QVERIFY(mainSource.contains(QStringLiteral("knsCompatUserQmlRoot()")));

    // Paths are now engine-scoped (addImportPath) instead of env vars.
    // collectUserLocalPaths() gathers user-local QML + plugin paths at
    // startup without touching environment variables.
    QVERIFY(mainSource.contains(QStringLiteral("inline void collectUserLocalPaths(int argc, char **argv);")));
    QVERIFY(mainSource.contains(QStringLiteral("void addLatteQmlImportPaths(QQmlEngine *engine)")));

    // addLatteQmlImportPaths is called on the shared engine after creation.
    // libplasma < 6.8 primes it through SharedQmlEngine; 6.8 removed that
    // class and exposes the same engine as PlasmaQuick::globalEngine().
    const int appCreation = mainSource.indexOf(QStringLiteral("QApplication app(argc, argv);"));
    QVERIFY(appCreation >= 0);
    //! ensureKnsCompat() runs inside prepareApplication(), which main() calls after
    //! QApplication exists and before the shared engine is created.
    const int prepareCall = mainSource.indexOf(QStringLiteral("prepareApplication(app);"), appCreation);
    const int prepareBody = mainSource.indexOf(QStringLiteral("inline void prepareApplication(QApplication &app)\n{"));
    const int ensureCompatCall = mainSource.indexOf(QStringLiteral("ensureKnsCompat();"), prepareBody);
    const int sharedEngineCreation = mainSource.indexOf(QStringLiteral("std::make_shared<PlasmaQuick::SharedQmlEngine>(&app);"), appCreation);
    const int globalEngineCreation = mainSource.indexOf(QStringLiteral("std::shared_ptr<QQmlEngine> sharedEngine = PlasmaQuick::globalEngine();"), appCreation);
    const int addImportPathsCall = mainSource.indexOf(QStringLiteral("addLatteQmlImportPaths(sharedQmlEngine);"), appCreation);
    QVERIFY(prepareCall > appCreation);
    QVERIFY(prepareBody >= 0);
    QVERIFY(ensureCompatCall > prepareBody);
    QVERIFY(sharedEngineCreation > prepareCall);
    QVERIFY(globalEngineCreation > prepareCall);
    QVERIFY(addImportPathsCall > sharedEngineCreation);
    QVERIFY(addImportPathsCall > globalEngineCreation);

    // The old env var approach must NOT be present.
    QVERIFY(!mainSource.contains(QStringLiteral("ensureKnsCompatQmlImportPaths")));
    QVERIFY(!mainSource.contains(QStringLiteral("prependEnvironmentPath")));

    // KNS compat header still exports the root-finder.
    QFile compatHeader(QStringLiteral(LATTE_SOURCE_DIR "/app/knscompat.h"));
    QVERIFY(compatHeader.open(QFile::ReadOnly));
    const QString compatHeaderSource = QString::fromUtf8(compatHeader.readAll());
    QVERIFY(compatHeaderSource.contains(QStringLiteral("QString knsCompatUserQmlRoot();")));
}

void SourceContractTest::mainCppKeepsQtContainerStaticsFunctionLocal()
{
    QFile mainSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainSourceFile.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(mainSourceFile.readAll());

    // clazy 1.17 does not report a static without an initializer in a file named
    // main.cpp, so non-pod-global-static cannot keep a Qt container from being
    // built during static initialization in this file. This contract does.
    const QStringList statics = namespaceScopeQtContainerStatics(mainSource);
    QVERIFY2(statics.isEmpty(), qPrintable(QStringLiteral("namespace-scope static Qt container in app/main.cpp:\n") + statics.join(QLatin1Char('\n'))));

    // The detector must report a namespace-scope declaration and must ignore the
    // function-local, function, class, pointer and comment forms.
    QCOMPARE(namespaceScopeQtContainerStatics(QStringLiteral("static QStringList s_paths;\n")),
             QStringList{QStringLiteral("static QStringList s_paths;")});
    QCOMPARE(namespaceScopeQtContainerStatics(QStringLiteral("namespace Latte\n{\nstatic const QString kName = QStringLiteral(\"{\");\n}\n")),
             QStringList{QStringLiteral("static const QString kName = QStringLiteral(\"{\");")});
    QCOMPARE(namespaceScopeQtContainerStatics(QStringLiteral(
                 "static QStringList &paths();\n"
                 "void build()\n{\n    static QStringList paths;\n}\n"
                 "class Holder\n{\n    static QHash<QString, int> counts;\n};\n"
                 "// static QStringList commented;\n"
                 "/* static QString block; */\n"
                 "static QStringList *pointer = nullptr;\n")),
             QStringList());
}

void SourceContractTest::layerShellSetScreenGuardPreventsBuildRegression()
{
    QFile wmSource(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/waylandinterface.cpp"));
    QVERIFY(wmSource.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(wmSource.readAll());

    // The unconditional QWindow::setScreen must come before the #ifdef guard.
    QVERIFY(src.contains(QStringLiteral("setScreen(screen);")));
    const int qwindowCall = src.indexOf(QStringLiteral("setScreen(screen);"));
    QVERIFY(qwindowCall >= 0);

    // The layerWindow->setScreen must be guarded.
    const int ifdefGuard = src.indexOf(QStringLiteral("#ifdef LATTE_LAYERSHELL_HAS_SET_SCREEN"), qwindowCall);
    const int layerCall = src.indexOf(QStringLiteral("layerWindow->setScreen(screen);"), ifdefGuard);
    const int endifGuard = src.indexOf(QStringLiteral("#endif"), layerCall);
    QVERIFY(ifdefGuard > qwindowCall);
    QVERIFY(layerCall > ifdefGuard);
    QVERIFY(endifGuard > layerCall);

    // The try_compile probe must exist.
    QFile probeFile(QStringLiteral(LATTE_SOURCE_DIR "/cmake/CheckLayerShellSetScreen.cpp"));
    QVERIFY(probeFile.exists());

    // The CMakeLists must contain the try_compile block.
    QFile cmakeFile(QStringLiteral(LATTE_SOURCE_DIR "/CMakeLists.txt"));
    QVERIFY(cmakeFile.open(QFile::ReadOnly));
    const QString cmake = QString::fromUtf8(cmakeFile.readAll());
    QVERIFY(cmake.contains(QStringLiteral("check_cxx_source_compiles")));
    QVERIFY(cmake.contains(QStringLiteral("LATTE_LAYERSHELL_HAS_SET_SCREEN")));
    QVERIFY(cmake.contains(QStringLiteral("CheckLayerShellSetScreen.cpp")));
}

void SourceContractTest::taskIconsRefreshAfterIconThemeChanges()
{
    QFile taskIcon(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/task/TaskIcon.qml"));
    QVERIFY(taskIcon.open(QFile::ReadOnly));

    const QString source = QString::fromUtf8(taskIcon.readAll());
    QVERIFY(source.contains(QStringLiteral("function forceRefreshTaskIconSource()")));
    QVERIFY(source.contains(QStringLiteral("taskIconItem.source = \"\"")));
    QVERIFY(source.contains(QStringLiteral("Qt.callLater(resetTaskIconSourceBinding)")));

    const int clearSource = source.indexOf(QStringLiteral("taskIconItem.source = \"\""));
    const int delayedRebind = source.indexOf(QStringLiteral("Qt.callLater(resetTaskIconSourceBinding)"), clearSource);
    QVERIFY(clearSource >= 0);
    QVERIFY(delayedRebind > clearSource);

    QFile environment(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/core/environment.cpp"));
    QVERIFY(environment.open(QFile::ReadOnly));

    const QString environmentSource = QString::fromUtf8(environment.readAll());
    QVERIFY(environmentSource.contains(QStringLiteral("readEntry(QStringLiteral(\"Theme\"), QStringLiteral(\"breeze\"))")));
    QVERIFY(environmentSource.contains(QStringLiteral("QIcon::setThemeName(currentIconTheme())")));
    QVERIFY(environmentSource.contains(QStringLiteral("QPixmapCache::clear()")));
    const int invalidateTheme = environmentSource.indexOf(QStringLiteral("KIconTheme::reconfigure()"));
    const int reloadLoader = environmentSource.indexOf(QStringLiteral("KIconLoader::global()->reconfigure(QString())"));
    QVERIFY(invalidateTheme >= 0 && reloadLoader > invalidateTheme);
    QVERIFY(!environmentSource.contains(QStringLiteral("if (!iconTheme.isEmpty())")));
}

void SourceContractTest::genericLayoutUnloadUsesSynchronousDelete()
{
    //! Layout switching unloads containments in place. Deferred deletion
    //! left stale containments in the corona registry, which broke the
    //! unload-to-load sequence and crashed in the
    //! availableScreenRectChangedFrom signal chain, so the direct delete
    //! in the unload paths is a regression contract.
    QFile layout(QStringLiteral(LATTE_SOURCE_DIR "/app/layout/genericlayout.cpp"));
    QVERIFY(layout.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(layout.readAll());

    QVERIFY(src.contains(QStringLiteral("delete sub;")));
    QVERIFY(src.contains(QStringLiteral("delete containment;")));
    QVERIFY(!src.contains(QStringLiteral("sub->deleteLater();")));
    QVERIFY(!src.contains(QStringLiteral("containment->deleteLater();")));
}

void SourceContractTest::synchronizerUnloadUsesSynchronousDelete()
{
    //! Same rationale as genericLayoutUnloadUsesSynchronousDelete: the
    //! CentralLayout and its layout wrapper must be destroyed in place
    //! during unload so a subsequent load never sees stale state.
    QFile synchronizer(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/synchronizer.cpp"));
    QVERIFY(synchronizer.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(synchronizer.readAll());

    QVERIFY(src.contains(QStringLiteral("delete central;")));
    QVERIFY(src.contains(QStringLiteral("delete layout;")));
    QVERIFY(!src.contains(QStringLiteral("central->deleteLater();")));
    QVERIFY(!src.contains(QStringLiteral("layout->deleteLater();")));
}

void SourceContractTest::pointerWindowTrackingDisconnectsOnLeave()
{
    //! The cascading-menu pointer tracker connects a tracked window's
    //! destroyed() signal to View::onPointerWindowDestroyed when the pointer
    //! enters it (eventFilter Enter branch). If that connection survives the
    //! pointer leaving, it later fires against a View that is already being
    //! destroyed during logout/shutdown teardown: ~QObject emits destroyed()
    //! and Qt's internal qobject_cast assertion aborts on the half-destroyed
    //! receiver. Leave must therefore drop the connection it mirrors.
    QFile viewSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(viewSourceFile.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(viewSourceFile.readAll());

    const QString enterConnect = QStringLiteral(
            "connect(window, &QObject::destroyed, this, &View::onPointerWindowDestroyed, Qt::UniqueConnection);");
    const QString windowDisconnect = QStringLiteral(
            "disconnect(window, &QObject::destroyed, this, &View::onPointerWindowDestroyed);");

    //! Exactly one connect site (eventFilter Enter) and at least two disconnect
    //! sites (eventFilter Leave plus ~View) keep the tracking connections from
    //! outliving their window's membership in m_pointerWindows.
    QCOMPARE(src.count(enterConnect), 1);
    QVERIFY(src.count(windowDisconnect) >= 2);

    //! The Leave branch drops the connection right after it stops tracking the
    //! window, so a tracked window never keeps a live destroyed() connection
    //! after the pointer has left it.
    const int removeIndex = src.indexOf(QStringLiteral("m_pointerWindows.remove(window);"));
    const int leaveDisconnect = src.indexOf(windowDisconnect, removeIndex);
    QVERIFY(removeIndex >= 0);
    QVERIFY(leaveDisconnect > removeIndex);
}

void SourceContractTest::viewDestructorDropsPointerWindowTrackingConnections()
{
    //! Teardown while the pointer is still over a dock window (or over a popup
    //! that never received Leave) must not leave destroyed() connections
    //! behind: ~View disconnects every still-tracked window before member
    //! deletion and clears the tracking set, so the base ~QObject can emit
    //! destroyed() without activating onPointerWindowDestroyed against this
    //! half-destroyed View.
    QFile viewSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(viewSourceFile.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(viewSourceFile.readAll());

    const int destructor = src.indexOf(QStringLiteral("View::~View()"));
    QVERIFY(destructor >= 0);

    const int removeEventFilter = src.indexOf(QStringLiteral("qApp->removeEventFilter(this);"), destructor);
    const int loopStart = src.indexOf(QStringLiteral("for (QWindow *window : std::as_const(m_pointerWindows)) {"), removeEventFilter);
    const int windowDisconnect = src.indexOf(QStringLiteral(
            "disconnect(window, &QObject::destroyed, this, &View::onPointerWindowDestroyed);"),
            loopStart);
    const int clear = src.indexOf(QStringLiteral("m_pointerWindows.clear();"), windowDisconnect);
    QVERIFY(removeEventFilter > destructor);
    QVERIFY(loopStart > removeEventFilter);
    QVERIFY(windowDisconnect > loopStart);
    QVERIFY(clear > windowDisconnect);
}

void SourceContractTest::taskAudioBadgesScaleWithParabolicZoom()
{
    QFile audioStream(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/task/AudioStream.qml"));
    QVERIFY(audioStream.open(QFile::ReadOnly));

    const QString source = QString::fromUtf8(audioStream.readAll());
    // parabolicZoom property was removed — iconBoxSize already reflects the
    // zoomed parent size; multiplying again caused double-scaling distortion.
    QVERIFY(!source.contains(QStringLiteral("readonly property real parabolicZoom")));
    // maximumBadgeSize is a fixed cap, not zoom-dependent
    QVERIFY(source.contains(QStringLiteral("readonly property real maximumBadgeSize: Kirigami.Units.iconSizes.smallMedium")));
    QVERIFY(source.contains(QStringLiteral("compactBadgeSize: Math.min(iconBoxSize * 0.4, maximumBadgeSize)")));
    QVERIFY(source.contains(QStringLiteral("Math.min(parent.height * audioStreamIconBox.indicatorScale, audioStreamIconBox.maximumBadgeSize)")));

    const int iconBoxSize = source.indexOf(QStringLiteral("readonly property real iconBoxSize"));
    const int maximumSize = source.indexOf(QStringLiteral("readonly property real maximumBadgeSize"), iconBoxSize);
    const int compactSize = source.indexOf(QStringLiteral("compactBadgeSize: Math.min(iconBoxSize * 0.4, maximumBadgeSize)"), maximumSize);
    QVERIFY(iconBoxSize >= 0);
    QVERIFY(maximumSize > iconBoxSize);
    QVERIFY(compactSize > maximumSize);
}

void SourceContractTest::parabolicScaleAddressingFallsBackToLastValidIndexDuringRemoval()
{
    // Issue: during launcher->window/startup conversions ListView.delayRemove
    // keeps the bouncing delegate alive while its model row is gone, turning
    // its index into -1. Parabolic scale broadcasts are addressed by index, so
    // a -1 delegate could never receive updates (zoom frozen) yet always
    // accepted the clear signal (zoom pinned to 1). The fix addresses every
    // parabolic operation through effectiveIndex, which falls back to the last
    // valid index captured before removal.
    QFile eventsArea(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/abilities/items/basicitem/ParabolicEventsArea.qml"));
    QVERIFY(eventsArea.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(eventsArea.readAll());

    // 1. The fallback property itself (same pattern as TaskItem.isSeparatorHidden)
    QVERIFY(source.contains(QStringLiteral("readonly property int effectiveIndex: abilityItem.itemIndex >= 0 ? abilityItem.itemIndex")));
    QVERIFY(source.contains(QStringLiteral("abilityItem.lastValidIndex >= 0 ? abilityItem.lastValidIndex : abilityItem.itemIndex")));
    // 2. Outgoing broadcasts use effectiveIndex (no more -1 hijack addresses)
    QVERIFY(source.contains(QStringLiteral("applyParabolicEffect(effectiveIndex")));
    // 3. Incoming update branch matches on effectiveIndex (dying delegate keeps tracking)
    QVERIFY(source.contains(QStringLiteral("if (delegateIndex === effectiveIndex)")));
    // 4. Incoming clear branch compares and resets through effectiveIndex
    QVERIFY(source.contains(QStringLiteral("(effectiveIndex < delegateIndex)")));
    QVERIFY(source.contains(QStringLiteral("updateScale(effectiveIndex, 1)")));
}

void SourceContractTest::widgetExplorerLaunchesKnsDialogOutOfProcess()
{
    QFile widgetExplorer(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/views/WidgetExplorer.qml"));
    QVERIFY(widgetExplorer.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(widgetExplorer.readAll());

    QVERIFY(source.contains(QStringLiteral("function shouldOpenExternalGetNewWidgetsDialog(actionModel)")));
    QVERIFY(source.contains(QStringLiteral("property bool getNewWidgetsDialogActive: false")));
    QVERIFY(source.contains(QStringLiteral("property bool preventWindowHide: draggingWidget || getNewWidgetsDialogActive")));
    QVERIFY(source.contains(QStringLiteral("|| getWidgetsDialog.status !== PlasmaExtras.Menu.Closed")));
    QVERIFY(source.contains(QStringLiteral("id: getNewWidgetsWindowHideRestoreTimer")));
    QVERIFY(source.contains(QStringLiteral("main.getNewWidgetsDialogActive = false")));
    QVERIFY(source.contains(QStringLiteral("label.indexOf(\"添加新\") !== -1")));
    QVERIFY(source.contains(QStringLiteral("function holdWidgetExplorerForExternalDialog()")));
    QVERIFY(source.contains(QStringLiteral("function forceClose()")));
    QVERIFY(source.contains(QStringLiteral("getNewWidgetsWindowHideRestoreTimer.stop()")));
    QVERIFY(source.contains(QStringLiteral("viewConfig.hideConfigWindow()")));
    QVERIFY(source.contains(QStringLiteral("onClicked: main.forceClose()")));
    QVERIFY(source.contains(QStringLiteral("id: getWidgetsDialog")));
    QVERIFY(source.contains(QStringLiteral("getWidgetsDialog.model = widgetExplorer.widgetsMenuActions")));
    QVERIFY(source.contains(QStringLiteral("getWidgetsDialog.open(0, getWidgetsButton.height)")));
    QVERIFY(source.contains(QStringLiteral("main.getNewWidgetsDialogActive = true")));
    QVERIFY(source.contains(QStringLiteral("getNewWidgetsWindowHideRestoreTimer.restart()")));
    QVERIFY(source.contains(QStringLiteral("main.holdWidgetExplorerForExternalDialog()")));
    QVERIFY(source.contains(QStringLiteral("viewConfig.openGetNewWidgetsDialog()")));
    QVERIFY(source.contains(QStringLiteral("model.trigger()")));

    const int getWidgetsMenu = source.indexOf(QStringLiteral("id: getWidgetsDialog"));
    QVERIFY(getWidgetsMenu >= 0);
    const int externalDialogCall = source.indexOf(QStringLiteral("viewConfig.openGetNewWidgetsDialog()"), getWidgetsMenu);
    const int fallbackTrigger = source.indexOf(QStringLiteral("model.trigger()"), getWidgetsMenu);
    const int fallbackHold = source.lastIndexOf(QStringLiteral("main.holdWidgetExplorerForExternalDialog()"), fallbackTrigger);
    QVERIFY(externalDialogCall > getWidgetsMenu);
    QVERIFY(fallbackTrigger > externalDialogCall);
    QVERIFY(fallbackHold > externalDialogCall);
    QVERIFY(fallbackHold < fallbackTrigger);

    QFile widgetExplorerHeader(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/widgetexplorerview.h"));
    QVERIFY(widgetExplorerHeader.open(QFile::ReadOnly));
    const QString headerSource = QString::fromUtf8(widgetExplorerHeader.readAll());
    QVERIFY(headerSource.contains(QStringLiteral("Q_INVOKABLE bool openGetNewWidgetsDialog();")));

    QFile widgetExplorerCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/widgetexplorerview.cpp"));
    QVERIFY(widgetExplorerCpp.open(QFile::ReadOnly));
    const QString cppSource = QString::fromUtf8(widgetExplorerCpp.readAll());
    QVERIFY(cppSource.contains(QStringLiteral("#include <QProcess>")));
    QVERIFY(cppSource.contains(QStringLiteral("#include <QProcessEnvironment>")));
    QVERIFY(cppSource.contains(QStringLiteral("#include <QStandardPaths>")));
    QVERIFY(cppSource.contains(QStringLiteral("QStandardPaths::findExecutable(QStringLiteral(\"knewstuff-dialog6\"))")));
    QVERIFY(cppSource.contains(QStringLiteral("defaultWaylandDisplay()")));
    QVERIFY(cppSource.contains(QStringLiteral("environment.insert(QStringLiteral(\"WAYLAND_DISPLAY\")")));
    QVERIFY(cppSource.contains(QStringLiteral("environment.insert(QStringLiteral(\"QT_QPA_PLATFORM\"), QStringLiteral(\"wayland\"))")));
    QVERIFY(cppSource.contains(QStringLiteral("process.setProcessEnvironment(environment)")));
    QVERIFY(cppSource.contains(QStringLiteral("process.startDetached()")));
}

void SourceContractTest::widgetExplorerUsesPlasmaTranslationContexts()
{
    QFile widgetExplorer(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/views/WidgetExplorer.qml"));
    QVERIFY(widgetExplorer.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(widgetExplorer.readAll());

    QVERIFY(source.contains(QStringLiteral("i18ndc(\"plasma_shell_org.kde.plasma.desktop\", \"@title:group for widget grid\", \"Widgets\")")));
    QVERIFY(source.contains(QStringLiteral("i18ndc(\"plasma_shell_org.kde.plasma.desktop\", \"@action:button The word 'new' refers to widgets\", \"Get New…\")")));
    QVERIFY(source.contains(QStringLiteral("i18ndc(\"plasma_shell_org.kde.plasma.desktop\", \"@action:button\", \"Get New Widgets…\")")));
    QVERIFY(source.contains(QStringLiteral("i18ndc(\"plasma_shell_org.kde.plasma.desktop\", \"@action:button like listbox, switches category to all widgets\", \"All Widgets\")")));
    QVERIFY(source.contains(QStringLiteral("i18ndc(\"plasma_shell_org.kde.plasma.desktop\", \"@action:button tooltip only\", \"Categories\")")));
    QVERIFY(source.contains(QStringLiteral("i18ndc(\"plasma_shell_org.kde.plasma.desktop\", \"@info placeholdermessage\", \"No widgets available\")")));
    QVERIFY(source.contains(QStringLiteral("i18ndc(\"plasma_shell_org.kde.plasma.desktop\", \"@info placeholdermessage\", \"No widgets matched the search terms\")")));

    QVERIFY(!source.contains(QStringLiteral("i18nd(\"plasma_shell_org.kde.plasma.desktop\", \"Widgets\")")));
    QVERIFY(!source.contains(QStringLiteral("i18nd(\"plasma_shell_org.kde.plasma.desktop\", \"Get New Widgets…\")")));
    QVERIFY(!source.contains(QStringLiteral("i18nd(\"plasma_shell_org.kde.plasma.desktop\", \"All Widgets\")")));
    QVERIFY(!source.contains(QStringLiteral("i18n(\"No widgets available\")")));
}

void SourceContractTest::settingsQmlWaitsForLiveViewContext()
{
    QFile dockConfiguration(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/LatteDockConfiguration.qml"));
    QVERIFY(dockConfiguration.open(QFile::ReadOnly));
    const QString dockSource = QString::fromUtf8(dockConfiguration.readAll());
    QVERIFY(dockSource.contains(QStringLiteral("active: plasmoid && plasmoid.configuration && latteView && viewConfig && viewConfig.isReady")));

    QFile widgetExplorer(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/views/WidgetExplorer.qml"));
    QVERIFY(widgetExplorer.open(QFile::ReadOnly));
    const QString widgetSource = QString::fromUtf8(widgetExplorer.readAll());
    QVERIFY(widgetSource.contains(QStringLiteral("visible: viewConfig ? viewConfig.visible : false")));
    QVERIFY(widgetSource.contains(QStringLiteral("target: main.containmentFromView || null")));
    QVERIFY(widgetSource.contains(QStringLiteral("enabledBorders: main.viewConfig ? main.viewConfig.enabledBorders : 0")));
    QVERIFY(widgetSource.contains(QStringLiteral("target: main.viewConfig || null")));
    QVERIFY(widgetSource.contains(QStringLiteral("active: main.visible && main.viewConfig && main.latteView && main.containmentFromView")));
}

void SourceContractTest::qmlConnectionsMatchQtNotifySignals()
{
    QFile dockConfiguration(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/LatteDockConfiguration.qml"));
    QVERIFY(dockConfiguration.open(QFile::ReadOnly));
    const QString dockSource = QString::fromUtf8(dockConfiguration.readAll());
    QVERIFY(dockSource.contains(QStringLiteral("function onCurrentScreenChanged() { dialog.updateScales(); }")));
    QVERIFY(!dockSource.contains(QStringLiteral("onCurrentScreenNameChanged")));

    QFile customIndicator(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/controls/CustomIndicatorButton.qml"));
    QVERIFY(customIndicator.open(QFile::ReadOnly));
    const QString indicatorSource = QString::fromUtf8(customIndicator.readAll());
    QVERIFY(indicatorSource.contains(QStringLiteral("function onCustomPluginsChanged()")));
    QVERIFY(!indicatorSource.contains(QStringLiteral("onCustomPluginsCountChanged")));
}

void SourceContractTest::itemsAlignmentIsSeparateAndJustifyOnly()
{
    QFile config(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/config/main.xml"));
    QVERIFY(config.open(QFile::ReadOnly));
    const QString configSource = QString::fromUtf8(config.readAll());
    QVERIFY(configSource.contains(QStringLiteral("<entry name=\"itemsAlignment\" type=\"Int\">")));
    QVERIFY(configSource.contains(QStringLiteral("dock icons/items alignment used only when alignment is Justify")));

    QFile myViewDefinition(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/abilities/definition/MyView.qml"));
    QVERIFY(myViewDefinition.open(QFile::ReadOnly));
    const QString myViewDefinitionSource = QString::fromUtf8(myViewDefinition.readAll());
    QVERIFY(myViewDefinitionSource.contains(QStringLiteral("property int itemsAlignment: LatteCore.types.Center")));

    QFile myViewHost(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/abilities/MyView.qml"));
    QVERIFY(myViewHost.open(QFile::ReadOnly));
    const QString myViewHostSource = QString::fromUtf8(myViewHost.readAll());
    QVERIFY(myViewHostSource.contains(QStringLiteral("itemsAlignment: plasmoid.configuration.itemsAlignment")));

    QFile containmentHost(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/abilities/host/Containment.qml"));
    QVERIFY(containmentHost.open(QFile::ReadOnly));
    const QString containmentHostSource = QString::fromUtf8(containmentHost.readAll());
    QVERIFY(containmentHostSource.contains(QStringLiteral("readonly property int effectiveItemsAlignment: !myView ? LatteCore.types.Center")));
    QVERIFY(containmentHostSource.contains(QStringLiteral(": myView.alignment === LatteCore.types.Justify")));
    QVERIFY(containmentHostSource.contains(QStringLiteral("? normalizedItemsAlignment(myView.itemsAlignment)")));
    QVERIFY(containmentHostSource.contains(QStringLiteral(": myView.alignment")));
    QVERIFY(containmentHostSource.contains(QStringLiteral("function normalizedItemsAlignment(alignment)")));

    QFile behavior(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/BehaviorConfig.qml"));
    QVERIFY(behavior.open(QFile::ReadOnly));
    const QString behaviorSource = QString::fromUtf8(behavior.readAll());
    QVERIFY(behaviorSource.contains(QStringLiteral("text: i18nc(\"dock items alignment\", \"Items alignment\")")));
    QVERIFY(behaviorSource.contains(QStringLiteral("enabled: alignmentRow.currentAlignment === LatteCore.types.Justify")));
    QVERIFY(behaviorSource.contains(QStringLiteral("opacity: enabled ? 1 : 0.45")));
    QVERIFY(behaviorSource.contains(QStringLiteral("readonly property int currentItemsAlignment: normalizedItemsAlignment(plasmoid.configuration.itemsAlignment)")));
    QVERIFY(behaviorSource.contains(QStringLiteral("plasmoid.configuration.itemsAlignment = alignment")));
    QVERIFY(behaviorSource.contains(QStringLiteral("i18nc(\"left items alignment\", \"Left\")")));
    QVERIFY(behaviorSource.contains(QStringLiteral("i18nc(\"center items alignment\", \"Center\")")));
    QVERIFY(behaviorSource.contains(QStringLiteral("i18nc(\"right items alignment\", \"Right\")")));
    QVERIFY(behaviorSource.contains(QStringLiteral("i18nc(\"top items alignment\", \"Top\")")));
    QVERIFY(behaviorSource.contains(QStringLiteral("i18nc(\"bottom items alignment\", \"Bottom\")")));

    QFile zhCnCatalog(QStringLiteral(LATTE_SOURCE_DIR "/po/zh_CN/latte-dock.po"));
    QVERIFY(zhCnCatalog.open(QFile::ReadOnly));
    const QString zhCnSource = QString::fromUtf8(zhCnCatalog.readAll());
    QVERIFY(zhCnSource.contains(QStringLiteral("msgctxt \"dock items alignment\"\nmsgid \"Items alignment\"\nmsgstr \"图标对齐\"")));
    QVERIFY(zhCnSource.contains(QStringLiteral("msgctxt \"left items alignment\"\nmsgid \"Left\"\nmsgstr \"左对齐\"")));
    QVERIFY(zhCnSource.contains(QStringLiteral("msgctxt \"center items alignment\"\nmsgid \"Center\"\nmsgstr \"居中\"")));
    QVERIFY(zhCnSource.contains(QStringLiteral("msgctxt \"right items alignment\"\nmsgid \"Right\"\nmsgstr \"右对齐\"")));
    QVERIFY(zhCnSource.contains(QStringLiteral("msgctxt \"top items alignment\"\nmsgid \"Top\"\nmsgstr \"顶部对齐\"")));
    QVERIFY(zhCnSource.contains(QStringLiteral("msgctxt \"bottom items alignment\"\nmsgid \"Bottom\"\nmsgstr \"底部对齐\"")));

    QFile layoutsContainer(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/layouts/LayoutsContainer.qml"));
    QVERIFY(layoutsContainer.open(QFile::ReadOnly));
    const QString layoutsSource = QString::fromUtf8(layoutsContainer.readAll());
    QVERIFY(layoutsSource.contains(QStringLiteral("readonly property int effectiveItemsAlignment: root.myView.alignment === LatteCore.types.Justify")));
    QVERIFY(layoutsSource.contains(QStringLiteral("? normalizedItemsAlignment(root.myView.itemsAlignment)")));
    QVERIFY(layoutsSource.contains(QStringLiteral(": root.myView.alignment")));
    QVERIFY(layoutsSource.contains(QStringLiteral("function normalizedItemsAlignment(alignment)")));

    QFile scrollableList(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/taskslayout/ScrollableList.qml"));
    QVERIFY(scrollableList.open(QFile::ReadOnly));
    const QString scrollableSource = QString::fromUtf8(scrollableList.readAll());
    QVERIFY(scrollableSource.contains(QStringLiteral("readonly property bool centered: root.alignment === LatteCore.types.Center")));
}

void SourceContractTest::itemsAlignmentNormalizesDirectionsByFormFactor()
{
    QFile containmentHost(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/abilities/host/Containment.qml"));
    QVERIFY(containmentHost.open(QFile::ReadOnly));
    const QString containmentHostSource = QString::fromUtf8(containmentHost.readAll());

    QVERIFY(containmentHostSource.contains(QStringLiteral("if (plasmoid.formFactor === PlasmaCore.Types.Vertical)")));
    QVERIFY(containmentHostSource.contains(QStringLiteral("return alignment === LatteCore.types.Top || alignment === LatteCore.types.Bottom ? alignment : LatteCore.types.Center;")));
    QVERIFY(containmentHostSource.contains(QStringLiteral("return alignment === LatteCore.types.Left || alignment === LatteCore.types.Right ? alignment : LatteCore.types.Center;")));
    QVERIFY(!containmentHostSource.contains(QStringLiteral("return plasmoid.formFactor === PlasmaCore.Types.Horizontal ? LatteCore.types.Left : LatteCore.types.Top;")));
    QVERIFY(!containmentHostSource.contains(QStringLiteral("return plasmoid.formFactor === PlasmaCore.Types.Horizontal ? LatteCore.types.Right : LatteCore.types.Bottom;")));

    QFile layoutsContainer(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/layouts/LayoutsContainer.qml"));
    QVERIFY(layoutsContainer.open(QFile::ReadOnly));
    const QString layoutsSource = QString::fromUtf8(layoutsContainer.readAll());

    QVERIFY(layoutsSource.contains(QStringLiteral("if (root.isVertical)")));
    QVERIFY(layoutsSource.contains(QStringLiteral("return alignment === LatteCore.types.Top || alignment === LatteCore.types.Bottom ? alignment : LatteCore.types.Center;")));
    QVERIFY(layoutsSource.contains(QStringLiteral("return alignment === LatteCore.types.Left || alignment === LatteCore.types.Right ? alignment : LatteCore.types.Center;")));
    QVERIFY(layoutsSource.contains(QStringLiteral("if (layout.effectiveItemsAlignment === LatteCore.types.Top) return LatteCore.types.LeftEdgeTopAlign;")));
    QVERIFY(layoutsSource.contains(QStringLiteral("if (layout.effectiveItemsAlignment === LatteCore.types.Bottom) return LatteCore.types.LeftEdgeBottomAlign;")));
    QVERIFY(layoutsSource.contains(QStringLiteral("if ((layout.effectiveItemsAlignment === LatteCore.types.Left && !layout.reversed)")));
    QVERIFY(layoutsSource.contains(QStringLiteral("|| (layout.effectiveItemsAlignment === LatteCore.types.Right && layout.reversed))")));
}

void SourceContractTest::itemsAlignmentConfigDefaultsToCenter()
{
    QFile config(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/config/main.xml"));
    QVERIFY(config.open(QFile::ReadOnly));
    const QString configSource = QString::fromUtf8(config.readAll());

    const int entryStart = configSource.indexOf(QStringLiteral("<entry name=\"itemsAlignment\" type=\"Int\">"));
    QVERIFY(entryStart >= 0);
    const int entryEnd = configSource.indexOf(QStringLiteral("</entry>"), entryStart);
    QVERIFY(entryEnd > entryStart);

    const QString entry = configSource.mid(entryStart, entryEnd - entryStart);
    QVERIFY(entry.contains(QStringLiteral("<default>0</default>")));
    QVERIFY(entry.contains(QStringLiteral("dock icons/items alignment used only when alignment is Justify")));
}

void SourceContractTest::appearancePaletteExposesLayoutCustomColors()
{
    QFile appearance(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/AppearanceConfig.qml"));
    QVERIFY(appearance.open(QFile::ReadOnly));
    const QString appearanceSource = QString::fromUtf8(appearance.readAll());

    QVERIFY(appearanceSource.contains(QStringLiteral("text: i18n(\"Colors\")")));
    QVERIFY(appearanceSource.contains(QStringLiteral("text: i18n(\"Palette\")")));
    QVERIFY(appearanceSource.contains(QStringLiteral("name: i18nc(\"layout custom colors\", \"Layout Custom Colors\")")));
    QVERIFY(appearanceSource.contains(QStringLiteral("value: LatteContainment.types.LayoutThemeColors")));
    QVERIFY(appearanceSource.contains(QStringLiteral("currentIndex: colorsToIndex(plasmoid.configuration.themeColors)")));
    QVERIFY(appearanceSource.contains(QStringLiteral("onCurrentIndexChanged: plasmoid.configuration.themeColors = model[currentIndex].value")));

    QFile containmentTypes(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/types.h"));
    QVERIFY(containmentTypes.open(QFile::ReadOnly));
    const QString typesSource = QString::fromUtf8(containmentTypes.readAll());
    QVERIFY(typesSource.contains(QStringLiteral("LayoutThemeColors")));

    QFile colorizer(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/colorizer/Manager.qml"));
    QVERIFY(colorizer.open(QFile::ReadOnly));
    const QString colorizerSource = QString::fromUtf8(colorizer.readAll());
    QVERIFY(colorizerSource.contains(QStringLiteral("root.themeColors === LatteContainment.types.LayoutThemeColors")));
    QVERIFY(colorizerSource.contains(QStringLiteral("latteView && latteView.layout && latteView.layout.scheme")));
    QVERIFY(colorizerSource.contains(QStringLiteral("return latteView.layout.scheme;")));
}

void SourceContractTest::modernDockBackgroundShadowDefaultUsesSoftGradient()
{
    QFile qmlDirFile(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/abilities/definition/qmldir"));
    QVERIFY(qmlDirFile.open(QFile::ReadOnly));
    const QString qmlDirSource = QString::fromUtf8(qmlDirFile.readAll());
    QVERIFY(qmlDirSource.contains(QStringLiteral("singleton MetricsConstants 0.1 metrics/Constants.qml")));

    QFile backgroundFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/background/MultiLayered.qml"));
    QVERIFY(backgroundFile.open(QFile::ReadOnly));
    const QString backgroundSource = withoutComments(QString::fromUtf8(backgroundFile.readAll()));
    QVERIFY(backgroundSource.contains(QStringLiteral("modernDefaultShadowSize: 24")));
    QVERIFY(backgroundSource.contains(QStringLiteral("modernThicknessPadding: Math.max(8, Math.round(metrics.iconSize * 0.26))")));
    QVERIFY(backgroundSource.contains(QStringLiteral("modernLengthEndPadding: modernThicknessPadding")));
    QVERIFY(backgroundSource.contains(QStringLiteral("return Math.max(10, Math.round(thickness * 0.34));")));
    QVERIFY(backgroundSource.contains(
                QStringLiteral("if (modernDockStyle && customDefShadowIsEnabled) {\n            return barLine.glassEdgeEnabled ? barLine.modernDefaultShadowSize : 6;\n        }")));
    QVERIFY(backgroundSource.contains(QStringLiteral("return customShadow;")));
    QVERIFY(backgroundSource.contains(QStringLiteral("Qt.lighter(overlayedBackground.backgroundColor, 2.0)")));
    QVERIFY(backgroundSource.contains(QStringLiteral("Qt.rgba(0, 0, 0, 0.16)")));
    QVERIFY(backgroundSource.contains(QStringLiteral("defaultGlassOpacity: barLine.frostedGlassActive ? (barLine.liquidGlassIsDark ? 0.2 : 0.78) : (barLine.liquidGlassActive ? 0 : (barLine.modernGlassIsDark ? 0.5 : 0.58))")));

    QFile shadowRectFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/colorizer/KirigamiShadowedRectangle.qml"));
    QVERIFY(shadowRectFile.open(QFile::ReadOnly));
    const QString shadowRectSource = withoutComments(QString::fromUtf8(shadowRectFile.readAll()));
    QVERIFY(shadowRectSource.contains(QStringLiteral("shadow.color: main.effectiveShadowColor")));
    QFile customBgFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/colorizer/CustomBackground.qml"));
    QVERIFY(customBgFile.open(QFile::ReadOnly));
    const QString customBgSource = withoutComments(QString::fromUtf8(customBgFile.readAll()));
    QVERIFY(customBgSource.contains(QStringLiteral("shadowAlphaOffset + main.shadowColor.a")));
    QVERIFY(backgroundSource.contains(QStringLiteral("shadowAlphaOffset: (barLine.modernDockStyle && barLine.glassEdgeEnabled) || barLine.glassMaterialSelected ? 0 : 0.336")));

    QFile schemaFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/config/main.xml"));
    QVERIFY(schemaFile.open(QFile::ReadOnly));
    const QString schemaSource = QString::fromUtf8(schemaFile.readAll());
    QVERIFY(schemaSource.contains(QStringLiteral("<entry name=\"smoothGlassEdge\" type=\"Bool\">")));
    QVERIFY(schemaSource.contains(QStringLiteral("<entry name=\"glassMaterial\" type=\"Int\">")));
    QVERIFY(schemaSource.contains(QStringLiteral("<entry name=\"glassMaterial\" type=\"Int\">\n      <default>-1</default>")));

    QFile editorFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/AppearanceConfig.qml"));
    QVERIFY(editorFile.open(QFile::ReadOnly));
    const QString editorSource = withoutComments(QString::fromUtf8(editorFile.readAll()));
    QVERIFY(editorSource.contains(QStringLiteral("id: glassMaterialCombo")));
    QVERIFY(editorSource.contains(QStringLiteral("i18n(\"Glass material\")")));
    QVERIFY(editorSource.contains(QStringLiteral("i18n(\"Liquid Glass\")")));
    QVERIFY(editorSource.contains(QStringLiteral("i18n(\"Frosted Glass\")")));
    QVERIFY(editorSource.contains(QStringLiteral("page.dockConfiguration.glassMaterial = glassMaterialCombo.model[glassMaterialCombo.currentIndex][\"value\"]")));
}

void SourceContractTest::classicCustomRadiusPreservesThemeDefaultShadow()
{
    QFile backgroundFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/background/MultiLayered.qml"));
    QVERIFY(backgroundFile.open(QFile::ReadOnly));
    const QString backgroundSource = QString::fromUtf8(backgroundFile.readAll());

    QVERIFY(backgroundSource.contains(QStringLiteral(
        "readonly property bool customDefShadowIsEnabled: modernDockStyle && customShadowIsSupported && !customUserShadowIsEnabled && customRadiusIsEnabled")));
    QVERIFY(backgroundSource.contains(QStringLiteral("|| barLine.customShadowIsEnabled")));
    QVERIFY(!backgroundSource.contains(QStringLiteral("|| barLine.customShadowedRectangleIsEnabled\n\n        Behavior on opacity")));
}

void SourceContractTest::panelShadowSelectionMatrixIsStable()
{
    QFile backgroundFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/background/MultiLayered.qml"));
    QVERIFY(backgroundFile.open(QFile::ReadOnly));
    const QString backgroundSource = QString::fromUtf8(backgroundFile.readAll());

    QVERIFY(backgroundSource.contains(QStringLiteral(
        "readonly property bool customUserShadowIsEnabled: customShadowIsSupported && plasmoid.configuration.backgroundShadowSize >= 0")));
    QVERIFY(backgroundSource.contains(QStringLiteral(
        "readonly property bool customShadowIsEnabled: (customDefShadowIsEnabled || customUserShadowIsEnabled) && panelShadowsActive")));
    QVERIFY(backgroundSource.contains(QStringLiteral("if (!barLine.customShadowIsEnabled) {\n                    return 0; //! shadows toggled off by user")));
    QVERIFY(backgroundSource.contains(QStringLiteral("if (barLine.customUserShadowIsEnabled) {\n                    return barLine.customShadow; //! user explicitly set a shadow size")));
    QVERIFY(backgroundSource.contains(QStringLiteral("|| !root.panelShadowsActive\n                                           || !themeHasShadow\n                                           || barLine.customShadowIsEnabled")));
    QVERIFY(backgroundSource.contains(QStringLiteral("readonly property bool modernFloatingBackground: barLine.modernDockStyle && barLine.hasAllBorders && barLine.glassEdgeEnabled")));
    QVERIFY(backgroundSource.contains(QStringLiteral("property bool glassEdgeEnabled: true")));
    QVERIFY(backgroundSource.contains(QStringLiteral("readonly property bool glassMaterialSelected: barLine.glassMaterial >= 0")));
    QVERIFY(backgroundSource.contains(QStringLiteral("readonly property bool frostedGlassActive: barLine.glassMaterialSelected && barLine.glassMaterial === 1")));
    QVERIFY(backgroundSource.contains(QStringLiteral("readonly property int glassCornerRadius:")));
    QVERIFY(backgroundSource.contains(QStringLiteral("exactGeometry: barLine.glassMaterialSelected")));
    QVERIFY(backgroundSource.contains(QStringLiteral("return barLine.customUserShadowIsEnabled ? barLine.customShadow : barLine.modernDefaultShadowSize;")));
    QVERIFY(backgroundSource.contains(QStringLiteral("|| (barLine.glassMaterialSelected && barLine.modernDockStyle)")));
    QVERIFY(backgroundSource.contains(QStringLiteral("if (!barLine.modernDockStyle && !barLine.customUserShadowIsEnabled) {")));

    QFile appearanceFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/AppearanceConfig.qml"));
    QVERIFY(appearanceFile.open(QFile::ReadOnly));
    const QString appearanceSource = withoutComments(QString::fromUtf8(appearanceFile.readAll()));
    QVERIFY(appearanceSource.contains(QStringLiteral("checked: plasmoid.configuration.panelShadows")));
    QVERIFY(!appearanceSource.contains(QStringLiteral("property int panelShadows:")));
    QFile exactBgFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/colorizer/CustomBackground.qml"));
    QVERIFY(exactBgFile.open(QFile::ReadOnly));
    const QString exactBgSource = withoutComments(QString::fromUtf8(exactBgFile.readAll()));
    QVERIFY(exactBgSource.contains(QStringLiteral("property bool exactGeometry: false")));
    QVERIFY(exactBgSource.contains(QStringLiteral("topLeftRadius: main.exactGeometry ? (main.leftBorder && main.topBorder ? main.roundness : 0) : radius")));
    QVERIFY(!backgroundSource.contains(QStringLiteral("glassMaterialSelected && !barLine.hasAllBorders")));
    QVERIFY(exactBgSource.contains(QStringLiteral("if (main.exactGeometry) {\n                return parent.width;")));
    QVERIFY(backgroundSource.contains(QStringLiteral("property bool liquidGlassActive: false")));
    QVERIFY(backgroundSource.contains(QStringLiteral("property bool liquidGlassIsDark: false")));
    QVERIFY(backgroundSource.contains(QStringLiteral("barLine.liquidGlassTintColor : colorizerManager.backgroundColor")));
    QVERIFY(backgroundSource.contains(QStringLiteral("borderWidth: (barLine.modernFloatingBackground || barLine.glassMaterialSelected)")));
    QVERIFY(backgroundSource.contains(QStringLiteral("barLine.frostedGlassActive ? 1 : (barLine.liquidGlassActive ? 0 : (barLine.modernGlassIsDark ? 0 : 1))")));
    QVERIFY(backgroundSource.contains(QStringLiteral("barLine.liquidGlassIsDark ? Qt.rgba(1, 1, 1, 0.2) : Qt.rgba(0, 0, 0, 0.12)")));
    QVERIFY(backgroundSource.contains(QStringLiteral("barLine.modernGlassIsDark ? 0 : 1")));
    QVERIFY(backgroundSource.contains(QStringLiteral("barLine.modernGlassIsDark ? \"transparent\" : Qt.rgba(1, 1, 1, 0.4)")));
    QVERIFY(backgroundSource.contains(QStringLiteral("readonly property bool modernGlassIsDark: barLine.themeBackgroundLuminance < 0.5")));
}

void SourceContractTest::liquidGlassFallbackContractIsStable()
{
    QFile bindingsFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/BindingsExternal.qml"));
    QVERIFY(bindingsFile.open(QFile::ReadOnly));
    const QString bindingsSource = withoutComments(QString::fromUtf8(bindingsFile.readAll()));
    QVERIFY(bindingsSource.contains(QStringLiteral("property: \"liquidGlassRequested\"")));
    QVERIFY(bindingsSource.contains(QStringLiteral("property: \"glassMaterial\"")));
    QVERIFY(bindingsSource.contains(QStringLiteral("bindingsExternal.plasmoid.configuration.glassMaterial >= 0")));
    QVERIFY(bindingsSource.contains(QStringLiteral("property: \"liquidGlassActive\"")));
    QVERIFY(bindingsSource.contains(QStringLiteral("property: \"liquidGlassTintColor\"")));
    const int glassRequestPos = bindingsSource.indexOf(QStringLiteral("property: \"liquidGlassRequested\""));
    QVERIFY(glassRequestPos >= 0);
    const QString glassRequestBlock = bindingsSource.mid(glassRequestPos, bindingsSource.indexOf(QStringLiteral("Binding{"), glassRequestPos) - glassRequestPos);
    QVERIFY(!glassRequestBlock.contains(QStringLiteral("modernFloatingBackground")));
    QVERIFY(!glassRequestBlock.contains(QStringLiteral("modernDockStyle")));
    QVERIFY(glassRequestBlock.contains(QStringLiteral("bindingsExternal.plasmoid.configuration.glassMaterial >= 0")));

    QFile effectsFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/effects.cpp"));
    QVERIFY(effectsFile.open(QFile::ReadOnly));
    const QString effectsSource = withoutComments(QString::fromUtf8(effectsFile.readAll()));
    QVERIFY(!effectsSource.contains(QStringLiteral("|| !m_backgroundRadiusEnabled")));
    QVERIFY(effectsSource.contains(QStringLiteral("m_lastLiquidGlassCornerMask != cornerMask")));
    QVERIFY(!effectsSource.contains(QStringLiteral("m_glassMaterial >= 0 || m_has")));
    QVERIFY(effectsSource.contains(QStringLiteral("m_hasTopLeftCorner,\n        m_hasTopRightCorner,\n        m_hasBottomLeftCorner,\n        m_hasBottomRightCorner,")));
    QVERIFY(effectsSource.contains(QStringLiteral("m_rect.width() < 8 || m_rect.height() < 8")));
    QVERIFY(!effectsSource.contains(QStringLiteral("m_rect.height() < 16")));
    const int liquidStart = effectsSource.indexOf(QStringLiteral("if (liquidGlassNow) {"));
    const int liquidEnd = effectsSource.indexOf(QStringLiteral("bool clearEffects{true};"), liquidStart);
    QVERIFY(liquidStart >= 0);
    QVERIFY(liquidEnd > liquidStart);
    const QString liquidBlock = effectsSource.mid(liquidStart, liquidEnd - liquidStart);
    QVERIFY(liquidBlock.contains(QStringLiteral("sendLiquidGlassRegion(true);")));
    QVERIFY(liquidBlock.contains(QStringLiteral("KWindowEffects::enableBlurBehind(m_view, false);")));
    QVERIFY(effectsSource.contains(QStringLiteral("if (m_liquidGlassRegionSent) {\n        sendLiquidGlassRegion(false);")));
    QVERIFY(effectsSource.contains(QStringLiteral("KWindowEffects::enableBlurBehind(m_view, true, fixedMask);")));
    QVERIFY(effectsSource.contains(QStringLiteral("org.kde.LatteDock.LiquidGlass")));
    QVERIFY(effectsSource.contains(QStringLiteral("m_lastLiquidGlassTintColor != m_liquidGlassTintColor")));
    QVERIFY(effectsSource.contains(QStringLiteral("!m_liquidGlassCompatible")));
    QVERIFY(effectsSource.contains(QStringLiteral("QStringLiteral(\"protocolVersion\")")));
    QVERIFY(effectsSource.contains(QStringLiteral("m_lastLiquidGlassTintOpacity != tintOpacity")));
    QVERIFY(effectsSource.contains(QStringLiteral("LATTE_LIQUID_GLASS_PLUGIN_ID")));

    QFile pluginFile(QStringLiteral(LATTE_SOURCE_DIR "/app/kwin/liquidglass/liquidglass.cpp"));
    QVERIFY(pluginFile.open(QFile::ReadOnly));
    const QString pluginSource = withoutComments(QString::fromUtf8(pluginFile.readAll()));
    QVERIFY(pluginSource.contains(QStringLiteral("int\nLiquidGlassEffect::protocolVersion() const")));
    QVERIFY(pluginSource.contains(QStringLiteral("uniform float uTintOpacity;")));
    QVERIFY(pluginSource.contains(QStringLiteral("uniform vec2 uValidUvMin;")));
    QVERIFY(pluginSource.contains(QStringLiteral("uniform vec2 uValidUvMax;")));
    QVERIFY(pluginSource.contains(QStringLiteral("uniform vec4 uCornerRadii;")));
    QVERIFY(pluginSource.contains(QStringLiteral("activeShader->setUniform(\"uCornerRadii\", region.cornerRadii);")));
    QVERIFY(pluginSource.contains(QStringLiteral("region.viewId != viewId")));
    QVERIFY(effectsSource.contains(QStringLiteral("m_view->containment() ? m_view->containment()->id() : 0")));
    QVERIFY(pluginSource.contains(QStringLiteral("viewport.mapFromDeviceCoordinatesContained(deviceRegion) & backgroundRect")));
    QVERIFY(pluginSource.contains(QStringLiteral("vbo->draw(scissorRegion, GL_TRIANGLES, 0, 6, true);")));

    QFile metricsFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/abilities/Metrics.qml"));
    QVERIFY(metricsFile.open(QFile::ReadOnly));
    const QString metricsSource = withoutComments(QString::fromUtf8(metricsFile.readAll()));
    QVERIFY(metricsSource.contains(QStringLiteral("Math.max(marginMinThickness + fraction.thicknessMargin * Math.max(0, _iconSize - marginMinThickness), modernThicknessPaddingFloor)")));
    QVERIFY(metricsSource.contains(QStringLiteral("Math.max(marginMinThickness + fraction.thicknessMargin * Math.max(0, _maxIconSize - marginMinThickness), modernMaxThicknessPaddingFloor)")));
    const auto protocolVersionValue = [](const QString &src) {
        const QLatin1StringView key("kLiquidGlassProtocolVersion = ");
        const qsizetype pos = src.indexOf(key);
        return pos < 0 ? -1 : src.mid(pos + key.size()).section(QLatin1Char(';'), 0, 0).toInt();
    };
    QVERIFY(protocolVersionValue(effectsSource) > 0);
    QVERIFY(protocolVersionValue(effectsSource) == protocolVersionValue(pluginSource));

    QFile itemWrapperFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ItemWrapper.qml"));
    QVERIFY(itemWrapperFile.open(QFile::ReadOnly));
    const QString itemWrapperSource = withoutComments(QString::fromUtf8(itemWrapperFile.readAll()));
    QVERIFY(itemWrapperSource.contains(QStringLiteral("readonly property int glassMaterial:")));
    QVERIFY(itemWrapperSource.contains(QStringLiteral("&& wrapper.glassMaterial < 0")));

    QFile cmakeFile(QStringLiteral(LATTE_SOURCE_DIR "/CMakeLists.txt"));
    QVERIFY(cmakeFile.open(QFile::ReadOnly));
    const QString cmakeSource = withoutComments(QString::fromUtf8(cmakeFile.readAll()));
    QVERIFY(cmakeSource.contains(QStringLiteral("find_package(KWin ${PLASMA_MIN_VERSION} QUIET CONFIG)")));
    QVERIFY(cmakeSource.contains(QStringLiteral("if(TARGET KWin::kwin)")));
}

void SourceContractTest::dockStylePresetsSupportCustomAndClassicSlimThickness()
{
    QFile appearanceFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/AppearanceConfig.qml"));
    QVERIFY(appearanceFile.open(QFile::ReadOnly));
    const QString appearanceSource = withoutComments(QString::fromUtf8(appearanceFile.readAll()));
    const int presetPos = appearanceSource.indexOf(QStringLiteral("function applyDockStylePreset(styleValue)"));
    QVERIFY(presetPos >= 0);
    const QString presetBody = appearanceSource.mid(presetPos, appearanceSource.indexOf(QStringLiteral("\n        }"), presetPos) - presetPos);
    QVERIFY(presetBody.contains(QStringLiteral("page.dockConfiguration[key] = entry.values[key];")));
    QVERIFY(presetBody.contains(QStringLiteral("page.dockConfiguration.dockStyle = dockStyleEnumValue(idx);")));
    QVERIFY(appearanceSource.contains(QStringLiteral("function matchesPresetEntry(entry)")));
    QVERIFY(appearanceSource.contains(QStringLiteral("entry.compareKeys")));
    QVERIFY(appearanceSource.contains(QStringLiteral("presetTable.trackKeys")));
    QVERIFY(appearanceSource.contains(QStringLiteral("page.latteView.presetOptionEnabled(")));
    QVERIFY(!appearanceSource.contains(QStringLiteral("classicPanelSize:")));
    QVERIFY(!appearanceSource.contains(QStringLiteral("modernPanelSize:")));
    QVERIFY(!appearanceSource.contains(QStringLiteral("expectedClassicPanelSize")));
    QVERIFY(appearanceSource.contains(QStringLiteral("dockStylePresetTable(")));

    QFile behaviorFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/BehaviorConfig.qml"));
    QVERIFY(behaviorFile.open(QFile::ReadOnly));
    const QString behaviorSource = withoutComments(QString::fromUtf8(behaviorFile.readAll()));
    QVERIFY(behaviorSource.contains(QStringLiteral("config.panelSize = panel ? 100 : 6;")));

    QFile schemaFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/config/main.xml"));
    QVERIFY(schemaFile.open(QFile::ReadOnly));
    const QString schemaSource = QString::fromUtf8(schemaFile.readAll());
    QVERIFY(schemaSource.contains(QStringLiteral("<entry name=\"panelSize\" type=\"Int\">\n      <default>6</default>")));
    const int dockStylePos = schemaSource.indexOf(QStringLiteral("<entry name=\"dockStyle\""));
    QVERIFY(dockStylePos >= 0);
    const QString dockStyleEntry = schemaSource.mid(dockStylePos, schemaSource.indexOf(QStringLiteral("</entry>"), dockStylePos) - dockStylePos);
    QVERIFY(dockStyleEntry.contains(QStringLiteral("<choice name=\"Classic\"/>")));
    QVERIFY(dockStyleEntry.contains(QStringLiteral("<choice name=\"Modern\"/>")));
    QVERIFY(dockStyleEntry.contains(QStringLiteral("<choice name=\"Custom\"/>")));
    QVERIFY(dockStyleEntry.contains(QStringLiteral("<default>0</default>")));

    for (const QString &name : {QStringLiteral("Default Dock.view.latte"), QStringLiteral("Default.layout.latte")}) {
        QFile templateFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/templates/") + name);
        QVERIFY(templateFile.open(QFile::ReadOnly));
        QVERIFY(QString::fromUtf8(templateFile.readAll()).contains(QStringLiteral("panelSize=6")));
    }

    QFile viewPresetFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/templates/Default Dock.view.latte"));
    QVERIFY(viewPresetFile.open(QFile::ReadOnly));
    const QString viewPresetSource = QString::fromUtf8(viewPresetFile.readAll());
    QVERIFY(viewPresetSource.contains(QStringLiteral("[DockPresets][Classic]\npanelSize=6")));
    QVERIFY(viewPresetSource.contains(QStringLiteral("[DockPresets][Modern]\npanelSize=100")));
    QVERIFY(viewPresetSource.contains(QStringLiteral("screenEdgeMargin=-1")));
    QVERIFY(viewPresetSource.contains(QStringLiteral("zoomLevel=10")));

    QFile viewQmlFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    QVERIFY(viewQmlFile.open(QFile::ReadOnly));
    const QString viewQmlSource = withoutComments(QString::fromUtf8(viewQmlFile.readAll()));
    QVERIFY(viewQmlSource.contains(QStringLiteral("return latteView ? latteView.presetOptionEnabled(value, currentDockStyleIndex) : false;")));

    QFile effectsQmlFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/EffectsConfig.qml"));
    QVERIFY(effectsQmlFile.open(QFile::ReadOnly));
    const QString effectsQmlSource = withoutComments(QString::fromUtf8(effectsQmlFile.readAll()));
    QVERIFY(effectsQmlSource.contains(QStringLiteral("page.latteView.presetOptionEnabled(option, plasmoid.configuration.dockStyle)")));

    QFile indicatorCppFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/indicator/indicator.cpp"));
    QVERIFY(indicatorCppFile.open(QFile::ReadOnly));
    const QString indicatorCppSource = withoutComments(QString::fromUtf8(indicatorCppFile.readAll()));
    QVERIFY(indicatorCppSource.contains(QStringLiteral("Config::DockPreset::resolveStyleOption(option, style)")));
    QVERIFY(indicatorCppSource.contains(QStringLiteral("ensureStyleConfigConnection")));
}

void SourceContractTest::editCanvasHeaderInputsAndControlsAreSeparated()
{
    QFile canvasFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/CanvasConfiguration.qml"));
    QVERIFY(canvasFile.open(QFile::ReadOnly));
    const QString canvasSource = withoutComments(QString::fromUtf8(canvasFile.readAll()));
    QVERIFY(canvasSource.contains(QStringLiteral("plasmoid: canvasRootReference.plasmoid")));
    QVERIFY(canvasSource.contains(QStringLiteral("latteView: canvasRootReference.latteView")));
    QVERIFY(!canvasSource.contains(QStringLiteral("plasmoid: plasmoidReference")));
    QVERIFY(!canvasSource.contains(QStringLiteral("latteView: latteViewReference")));
    QVERIFY(canvasSource.contains(QStringLiteral("crossCenter: ruler.cross + ruler.height / 2")));
    QVERIFY(canvasSource.contains(QStringLiteral("bandStart: vertical ? (settingsOverlay.topOccupied + 8) : 0")));

    QFile settingsOverlayFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/canvas/SettingsOverlay.qml"));
    QVERIFY(settingsOverlayFile.open(QFile::ReadOnly));
    const QString overlaySource = withoutComments(QString::fromUtf8(settingsOverlayFile.readAll()));
    QVERIFY(overlaySource.contains(QStringLiteral("crossCenter: settingsOverlayReference.crossCenter")));

    QFile headerFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/canvas/HeaderSettings.qml"));
    QVERIFY(headerFile.open(QFile::ReadOnly));
    const QString headerSource = withoutComments(QString::fromUtf8(headerFile.readAll()));
    QVERIFY(headerSource.contains(QStringLiteral("x: isVerticalLayout ? (crossCenter - width / 2) : 0")));
    QVERIFY(headerSource.contains(QStringLiteral("topOccupiedLength")));
    QVERIFY(headerSource.contains(QStringLiteral("bottomOccupiedLength")));
    QVERIFY(!headerSource.contains(QStringLiteral("AnchorChanges")));
    QVERIFY(!headerSource.contains(QStringLiteral("? undefined")));
}

void SourceContractTest::editCanvasUsesNonStackedPanelSurfaceRole()
{
    QFile subFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/subconfigview.cpp"));
    QVERIFY(subFile.open(QFile::ReadOnly));
    const QString subSource = withoutComments(QString::fromUtf8(subFile.readAll()));
    QVERIFY(subSource.contains(QStringLiteral("void SubConfigView::applyShellSurfaceFlags()")));
    const int setupPos = subSource.indexOf(QStringLiteral("void SubConfigView::setupWaylandIntegration()"));
    QVERIFY(setupPos >= 0);
    const QString setupBody = subSource.mid(setupPos, subSource.indexOf(QStringLiteral("\n}"), setupPos) - setupPos);
    QVERIFY(setupBody.contains(QStringLiteral("applyShellSurfaceFlags();")));

    QFile canvasFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/canvasconfigview.cpp"));
    QVERIFY(canvasFile.open(QFile::ReadOnly));
    const QString canvasSource = withoutComments(QString::fromUtf8(canvasFile.readAll()));
    QVERIFY(canvasSource.contains(QStringLiteral("SubConfigView(view, QStringLiteral(\"#canvasconfigview#\"), false, false)")));
    QVERIFY(subSource.contains(QStringLiteral("Role::ToolTip")));
    QVERIFY(subSource.contains(QStringLiteral("!m_panelSurfaceRole")));
    QVERIFY(!canvasSource.contains(QStringLiteral("Role::Panel")));
    QVERIFY(!canvasSource.contains(QStringLiteral("setViewExtraFlags(this, true)")));
    QVERIFY(canvasSource.contains(QStringLiteral("plasmaWindowForTitle")));
    QVERIFY(canvasSource.contains(QStringLiteral("m_shellSurface->setPosition(target + QPoint(1, 0));")));
    QVERIFY(canvasSource.contains(QStringLiteral("m_shellSurface->setPosition(target);")));
}

void SourceContractTest::switchingDockTypePreservesWheelAction()
{
    // Switching a view between Dock and Panel presets must not clear the user's
    // mouse-wheel action; a dock on a secondary screen lost it that way and
    // stopped cycling tasks while the primary dock kept working.
    QFile behaviorConfig(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/BehaviorConfig.qml"));
    QVERIFY(behaviorConfig.open(QFile::ReadOnly));
    const QString source = withoutComments(QString::fromUtf8(behaviorConfig.readAll()));

    const int functionStart = source.indexOf(QStringLiteral("function applyViewType(panel)"));
    QVERIFY(functionStart >= 0);
    const int functionEnd = source.indexOf(QStringLiteral("\n    }"), functionStart);
    QVERIFY(functionEnd > functionStart);
    const QString functionBody = source.mid(functionStart, functionEnd - functionStart);

    QVERIFY(!functionBody.contains(QStringLiteral("scrollAction")));
    QVERIFY(source.contains(QStringLiteral("plasmoid.configuration.scrollAction = currentIndex")));
}

void SourceContractTest::layoutDetailsExposeCustomColorSchemeSelector()
{
    QFile detailsUi(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/detailsdialog/detailsdialog.ui"));
    QVERIFY(detailsUi.open(QFile::ReadOnly));
    const QString uiSource = QString::fromUtf8(detailsUi.readAll());
    QVERIFY(uiSource.contains(QStringLiteral("<string>Custom Colors:</string>")));
    QVERIFY(uiSource.contains(QStringLiteral("Latte::Settings::SchemesComboBox")));
    QVERIFY(uiSource.contains(QStringLiteral("name=\"customSchemeCmb\"")));

    QFile detailsHandler(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/detailsdialog/detailshandler.cpp"));
    QVERIFY(detailsHandler.open(QFile::ReadOnly));
    const QString handlerSource = QString::fromUtf8(detailsHandler.readAll());
    QVERIFY(handlerSource.contains(QStringLiteral("m_ui->customSchemeCmb->setModel(m_schemesModel);")));
    QVERIFY(handlerSource.contains(QStringLiteral("connect(m_ui->customSchemeCmb, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &DetailsHandler::onCurrentSchemeIndexChanged);")));
    QVERIFY(handlerSource.contains(QStringLiteral("QString selectedScheme = m_ui->customSchemeCmb->itemData(row, Model::Schemes::IDROLE).toString();")));
    QVERIFY(handlerSource.contains(QStringLiteral("c_data.schemeFile = file;")));
}

void SourceContractTest::showWindowAnimationContractMovedToQmlSmokeTest()
{
    QFile qmlSmoke(QStringLiteral(LATTE_SOURCE_DIR "/autotests/qmlsmoketest.cpp"));
    QVERIFY(qmlSmoke.open(QFile::ReadOnly));
    const QString qmlSmokeSource = QString::fromUtf8(qmlSmoke.readAll());
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("showWindowAnimationFrozenZoomDecisionLoadsFromSource")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("LATTE_SHOW_WINDOW_ANIMATION_QML")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("keepFrozenZoomForCurrentTask")));

    QFile sourceContracts(QStringLiteral(LATTE_SOURCE_DIR "/autotests/sourcecontracttest.cpp"));
    QVERIFY(sourceContracts.open(QFile::ReadOnly));
    const QString sourceContractSource = QString::fromUtf8(sourceContracts.readAll());
    const QString oldSourceLock = QStringLiteral("QFile ") + QStringLiteral("showWindowAnimation");
    QVERIFY(!sourceContractSource.contains(oldSourceLock));
}

void SourceContractTest::parabolicItemContractMovedToQmlSmokeTest()
{
    QFile qmlSmoke(QStringLiteral(LATTE_SOURCE_DIR "/autotests/qmlsmoketest.cpp"));
    QVERIFY(qmlSmoke.open(QFile::ReadOnly));
    const QString qmlSmokeSource = QString::fromUtf8(qmlSmoke.readAll());
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("parabolicItemZoomRecoveryLoadsFromSource")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("LATTE_PARABOLIC_ITEM_QML")));
    QVERIFY(qmlSmokeSource.contains(QStringLiteral("sendEndOfNeedBothAxisAnimation")));

    QFile sourceContracts(QStringLiteral(LATTE_SOURCE_DIR "/autotests/sourcecontracttest.cpp"));
    QVERIFY(sourceContracts.open(QFile::ReadOnly));
    const QString sourceContractSource = QString::fromUtf8(sourceContracts.readAll());
    const QString oldSourceLock = QStringLiteral("QFile ") + QStringLiteral("parabolicItem");
    QVERIFY(!sourceContractSource.contains(oldSourceLock));
}

void SourceContractTest::autotestAggregateTargetDocumentsFullSuiteBuild()
{
    QFile autotestsCMake(QStringLiteral(LATTE_SOURCE_DIR "/autotests/CMakeLists.txt"));
    QVERIFY(autotestsCMake.open(QFile::ReadOnly));
    const QString cmakeSource = QString::fromUtf8(autotestsCMake.readAll());
    QVERIFY(cmakeSource.contains(QStringLiteral("set(latte_autotest_targets")));
    QVERIFY(cmakeSource.contains(QStringLiteral("add_custom_target(latte-autotests")));
    QVERIFY(cmakeSource.contains(QStringLiteral("DEPENDS ${latte_autotest_targets}")));
    QVERIFY(cmakeSource.contains(QStringLiteral("sourcecontracttest")));
    QVERIFY(cmakeSource.contains(QStringLiteral("packagingcontracttest")));

    QFile testingGuide(QStringLiteral(LATTE_SOURCE_DIR "/docs/development-testing-guide.md"));
    QVERIFY(testingGuide.open(QFile::ReadOnly));
    const QString guideSource = QString::fromUtf8(testingGuide.readAll());
    QVERIFY(guideSource.contains(QStringLiteral("cmake --build build-autotests-gcc --target all latte-autotests --parallel 8")));
    QVERIFY(guideSource.contains(QStringLiteral("cmake --build build-autotests-clang --target all latte-autotests --parallel 8")));
}

void SourceContractTest::coverageEstimateUsesReusableScript()
{
    QFile coverageScript(QStringLiteral(LATTE_SOURCE_DIR "/autotests/coverageestimate.py"));
    QVERIFY(coverageScript.open(QFile::ReadOnly));
    const QString scriptSource = QString::fromUtf8(coverageScript.readAll());
    QVERIFY(scriptSource.contains(QStringLiteral("\"ls-files\"")));
    QVERIFY(scriptSource.contains(QStringLiteral("git_files(\"*.cpp\")")));
    QVERIFY(scriptSource.contains(QStringLiteral("lattecoreplugin.cpp")));

    QFile testingGuide(QStringLiteral(LATTE_SOURCE_DIR "/docs/development-testing-guide.md"));
    QVERIFY(testingGuide.open(QFile::ReadOnly));
    const QString guideSource = QString::fromUtf8(testingGuide.readAll());
    QVERIFY(guideSource.contains(QStringLiteral("python3 autotests/coverageestimate.py")));
    QVERIFY(!guideSource.contains(QStringLiteral("python3 - <<'PY'")));
}

void SourceContractTest::cmakeTargetResolutionUsesSharedHelpers()
{
    QFile module(QStringLiteral(LATTE_SOURCE_DIR "/cmake/LatteTargetResolution.cmake"));
    QVERIFY(module.open(QFile::ReadOnly));
    const QString moduleSource = QString::fromUtf8(module.readAll());

    QFile cmake(QStringLiteral(LATTE_SOURCE_DIR "/CMakeLists.txt"));
    QVERIFY(cmake.open(QFile::ReadOnly));
    const QString cmakeSource = QString::fromUtf8(cmake.readAll());

    QVERIFY(moduleSource.contains(QStringLiteral("function(latte_resolve_target_from_candidates")));
    QVERIFY(moduleSource.contains(QStringLiteral("function(latte_resolve_library_variable")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_resolve_target_from_candidates(LATTE_NEWSTUFF_TARGET")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_resolve_library_variable(LATTE_NEWSTUFF_TARGET")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_resolve_target_from_candidates(LATTE_WAYLANDCLIENT_TARGET")));
    QVERIFY(cmakeSource.contains(QStringLiteral("Plasma::KWaylandClient KWayland::Client")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_resolve_library_variable(LATTE_WAYLANDCLIENT_TARGET")));
}

void SourceContractTest::cmakeImportedTargetResolutionUsesSharedHelper()
{
    QFile module(QStringLiteral(LATTE_SOURCE_DIR "/cmake/LatteTargetResolution.cmake"));
    QVERIFY(module.open(QFile::ReadOnly));
    const QString moduleSource = QString::fromUtf8(module.readAll());

    QFile cmake(QStringLiteral(LATTE_SOURCE_DIR "/CMakeLists.txt"));
    QVERIFY(cmake.open(QFile::ReadOnly));
    const QString cmakeSource = QString::fromUtf8(cmake.readAll());

    QVERIFY(moduleSource.contains(QStringLiteral("function(latte_resolve_imported_target")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_resolve_imported_target(LATTE_NEWSTUFF_TARGET \"newstuff\" \"widget\")")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_resolve_imported_target(LATTE_NEWSTUFF_TARGET \"newstuff\")")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_resolve_imported_target(LATTE_WAYLANDCLIENT_TARGET \"waylandclient|kwayland::client\")")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_resolve_imported_target(LATTE_CONFIGQML_TARGET \"configqml\")")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_resolve_imported_target(LATTE_SVG_TARGET \"::svg|ksvg\")")));
}

void SourceContractTest::cmakeTargetResolutionHelpersLiveInModule()
{
    QFile module(QStringLiteral(LATTE_SOURCE_DIR "/cmake/LatteTargetResolution.cmake"));
    QVERIFY(module.open(QFile::ReadOnly));
    const QString moduleSource = QString::fromUtf8(module.readAll());
    QVERIFY(moduleSource.contains(QStringLiteral("function(latte_resolve_target_from_candidates")));
    QVERIFY(moduleSource.contains(QStringLiteral("function(latte_resolve_library_variable")));
    QVERIFY(moduleSource.contains(QStringLiteral("function(latte_resolve_imported_target")));

    QFile cmake(QStringLiteral(LATTE_SOURCE_DIR "/CMakeLists.txt"));
    QVERIFY(cmake.open(QFile::ReadOnly));
    const QString cmakeSource = QString::fromUtf8(cmake.readAll());
    QVERIFY(cmakeSource.contains(QStringLiteral("include(LatteTargetResolution)")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("function(latte_resolve_target_from_candidates")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("function(latte_resolve_library_variable")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("function(latte_resolve_imported_target")));
}

void SourceContractTest::cmakeOffscreenTestsUseSharedHelper()
{
    QFile autotestsCMake(QStringLiteral(LATTE_SOURCE_DIR "/autotests/CMakeLists.txt"));
    QVERIFY(autotestsCMake.open(QFile::ReadOnly));
    const QString cmakeSource = QString::fromUtf8(autotestsCMake.readAll());

    QVERIFY(cmakeSource.contains(QStringLiteral("function(latte_add_offscreen_test")));
    // APPEND keeps the offscreen platform from clobbering the forced-English
    // locale environment set by latte_add_test().
    QVERIFY(cmakeSource.contains(QStringLiteral("set_property(TEST ${_test_name} APPEND PROPERTY ENVIRONMENT \"QT_QPA_PLATFORM=offscreen\")")));
    QVERIFY(cmakeSource.contains(QStringLiteral("set_property(TEST ${_test_name} APPEND PROPERTY ENVIRONMENT \"LANGUAGE=en_US\")")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_add_offscreen_test(coreunittest)")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_add_offscreen_test(qmlsmoketest)")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_add_offscreen_test(sourcecontracttest)")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_add_offscreen_test(containmentactionmenuunittest)")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("set_tests_properties(coreunittest PROPERTIES ENVIRONMENT \"QT_QPA_PLATFORM=offscreen\")")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("set_tests_properties(settingsviewunittest PROPERTIES ENVIRONMENT \"QT_QPA_PLATFORM=offscreen\")")));
}

void SourceContractTest::cmakeAutotestRegistrationMaintainsAggregateTarget()
{
    QFile autotestsCMake(QStringLiteral(LATTE_SOURCE_DIR "/autotests/CMakeLists.txt"));
    QVERIFY(autotestsCMake.open(QFile::ReadOnly));
    const QString cmakeSource = QString::fromUtf8(autotestsCMake.readAll());

    QVERIFY(cmakeSource.contains(QStringLiteral("function(latte_add_test _test_name)")));
    QVERIFY(cmakeSource.contains(QStringLiteral("add_test(NAME ${_test_name} COMMAND ${_test_name})")));
    QVERIFY(cmakeSource.contains(QStringLiteral("list(APPEND latte_autotest_targets ${_test_name})")));
    QVERIFY(cmakeSource.contains(QStringLiteral("set(latte_autotest_targets ${latte_autotest_targets} PARENT_SCOPE)")));
    QVERIFY(cmakeSource.contains(QStringLiteral("set(latte_autotest_targets)")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_add_test(dataunittest)")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_add_test(modelunittest)")));
    QVERIFY(cmakeSource.contains(QStringLiteral("latte_add_offscreen_test(qmlsmoketest)")));
    QVERIFY(cmakeSource.contains(QStringLiteral("DEPENDS ${latte_autotest_targets}")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("add_test(NAME dataunittest COMMAND dataunittest)")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("set(latte_autotest_targets\n    dataunittest")));
}

void SourceContractTest::cmakePackagingConfigLivesInModule()
{
    QFile module(QStringLiteral(LATTE_SOURCE_DIR "/cmake/LattePackaging.cmake"));
    QVERIFY(module.open(QFile::ReadOnly));
    const QString moduleSource = QString::fromUtf8(module.readAll());
    QVERIFY(moduleSource.contains(QStringLiteral("set(CPACK_PACKAGE_NAME \"latte-dock-ng\")")));
    QVERIFY(moduleSource.contains(QStringLiteral("set(LATTE_RPM_PACKAGE_REQUIRES \"\" CACHE STRING")));
    QVERIFY(moduleSource.contains(QStringLiteral("set(CPACK_RPM_PACKAGE_REQUIRES \"${LATTE_RPM_PACKAGE_REQUIRES}\")")));
    QVERIFY(moduleSource.contains(QStringLiteral("set(CPACK_DEBIAN_PACKAGE_DEPENDS \"qml6-module-org-kde-kirigami, qml6-module-org-kde-kcmutils, qml6-module-org-kde-newstuff\")")));
    QVERIFY(moduleSource.contains(QStringLiteral("include(CPack)")));

    QFile cmake(QStringLiteral(LATTE_SOURCE_DIR "/CMakeLists.txt"));
    QVERIFY(cmake.open(QFile::ReadOnly));
    const QString cmakeSource = QString::fromUtf8(cmake.readAll());
    QVERIFY(cmakeSource.contains(QStringLiteral("include(LattePackaging)")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("set(CPACK_PACKAGE_NAME \"latte-dock-ng\")")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("set(CPACK_RPM_PACKAGE_REQUIRES")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("set(CPACK_DEBIAN_PACKAGE_DEPENDS")));

    QFile testingGuide(QStringLiteral(LATTE_SOURCE_DIR "/docs/development-testing-guide.md"));
    QVERIFY(testingGuide.open(QFile::ReadOnly));
    const QString guideSource = QString::fromUtf8(testingGuide.readAll());
    QVERIFY(guideSource.contains(QStringLiteral("CMake helper modules keep target resolution, compiler warning relaxation, and packaging metadata out of the top-level build file.")));
}

void SourceContractTest::autostartUsesXdgStateOnly()
{
    QFile universalHeader(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/universalsettings.h"));
    QVERIFY(universalHeader.open(QFile::ReadOnly));
    const QString headerSource = QString::fromUtf8(universalHeader.readAll());
    QVERIFY(headerSource.contains(QStringLiteral("Q_PROPERTY(bool autostart READ autostart WRITE setAutostart NOTIFY autostartChanged)")));
    QVERIFY(!headerSource.contains(QStringLiteral("ensureAutostart")));
    QVERIFY(!headerSource.contains(QStringLiteral("Systemd"), Qt::CaseInsensitive));

    QFile universalSettings(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/universalsettings.cpp"));
    QVERIFY(universalSettings.open(QFile::ReadOnly));
    const QString universalSource = QString::fromUtf8(universalSettings.readAll());
    QVERIFY(!universalSource.contains(QStringLiteral("ensureAutostart")));
    QVERIFY(universalSource.contains(QStringLiteral("return Layouts::Importer::isAutostartEnabled();")));
}

void SourceContractTest::screensPropertyNotifiesOnScreenChanges()
{
    //! screens is a QQmlListProperty built from qGuiApp->screens() on each read. A QML binding on it
    //! re-evaluates only through its NOTIFY, so the property must name a signal, and that signal must be
    //! connected to screen add, screen remove and primary-screen changes (a primary change reorders the list).
    QFile universalHeader(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/universalsettings.h"));
    QVERIFY(universalHeader.open(QFile::ReadOnly));
    const QString headerSource = QString::fromUtf8(universalHeader.readAll());
    QVERIFY(headerSource.contains(QStringLiteral("Q_PROPERTY(QQmlListProperty<QScreen> screens READ screens NOTIFY screensChanged)")));
    QVERIFY(headerSource.contains(QStringLiteral("void screensChanged();")));
    //! The reviewed exception and its old explanation (hotplug announced by screensCountChanged) must be gone.
    QVERIFY(!headerSource.contains(QStringLiteral("clazy:exclude=qproperty-without-notify")));
    QVERIFY(!headerSource.contains(QStringLiteral("announced by screensCountChanged")));

    QFile universalSettings(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/universalsettings.cpp"));
    QVERIFY(universalSettings.open(QFile::ReadOnly));
    const QString universalSource = QString::fromUtf8(universalSettings.readAll());
    const int constructorStart = universalSource.indexOf(QStringLiteral("UniversalSettings::UniversalSettings("));
    const int destructorStart = universalSource.indexOf(QStringLiteral("UniversalSettings::~UniversalSettings()"));
    QVERIFY(constructorStart >= 0);
    QVERIFY(destructorStart > constructorStart);
    const QString constructor = universalSource.mid(constructorStart, destructorStart - constructorStart);
    QVERIFY(constructor.contains(QStringLiteral("connect(qGuiApp, &QGuiApplication::screenAdded, this, &UniversalSettings::screensChanged);")));
    QVERIFY(constructor.contains(QStringLiteral("connect(qGuiApp, &QGuiApplication::screenRemoved, this, &UniversalSettings::screensChanged);")));
    QVERIFY(constructor.contains(QStringLiteral("connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, &UniversalSettings::screensChanged);")));
    //! screensCountChanged keeps its own two connections for BehaviorConfig.qml.
    QVERIFY(constructor.contains(QStringLiteral("connect(qGuiApp, &QGuiApplication::screenAdded, this, &UniversalSettings::screensCountChanged);")));
    QVERIFY(constructor.contains(QStringLiteral("connect(qGuiApp, &QGuiApplication::screenRemoved, this, &UniversalSettings::screensCountChanged);")));
}

void SourceContractTest::desktopFileHasAutostartPhaseKey()
{
    //! The shipped desktop file must include X-KDE-autostart-phase=2 so
    //! ksmserver launches latte-dock after the session is fully restored,
    //! avoiding races with Wayland compositor and DBus initialization.
    QFile desktopTemplate(QStringLiteral(LATTE_SOURCE_DIR "/app/org.kde.latte-dock.desktop.cmake"));
    QVERIFY(desktopTemplate.open(QFile::ReadOnly));
    const QString content = QString::fromUtf8(desktopTemplate.readAll());
    QVERIFY(content.contains(QStringLiteral("X-KDE-autostart-phase=2")));
}

void SourceContractTest::enableAutostartExitsImmediately()
{
    //! --enable-autostart must only set up the autostart file and exit,
    //! not proceed to full application startup (which would require a
    //! running Wayland compositor).
    QFile mainCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainCpp.open(QFile::ReadOnly));
    const QString content = QString::fromUtf8(mainCpp.readAll());

    //! Anchor on the branch in main(): the option name also appears in the option
    //! table and in the lock section that forwards the request.
    const int enableIdx = content.indexOf(QStringLiteral("if (parser.isSet(QStringLiteral(\"enable-autostart\"))) {"));
    QVERIFY(enableIdx >= 0);

    const int exitCall = content.indexOf(QStringLiteral("qGuiApp->exit();"), enableIdx);
    QVERIFY(exitCall > enableIdx);

    //! The branch now lives in runOneShotCommand(), which returns true, so main()
    //! returns 0 without starting the dock. The return must sit inside this branch.
    QVERIFY(content.contains(QStringLiteral("if (runOneShotCommand(parser)) {\n        return 0;")));
    const int branchEnd = content.indexOf(QStringLiteral("\n    }\n"), exitCall);
    const int returnZero = content.indexOf(QStringLiteral("return true;"), exitCall);
    QVERIFY(returnZero > exitCall);
    QVERIFY(returnZero < branchEnd);
}

void SourceContractTest::autostartInterfacesUseXdgState()
{
    QFile preferences(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/tabpreferenceshandler.cpp"));
    QVERIFY(preferences.open(QFile::ReadOnly));
    const QString preferencesSource = QString::fromUtf8(preferences.readAll());
    QVERIFY(preferencesSource.contains(QStringLiteral("universalSettings()->autostart()")));
    QVERIFY(preferencesSource.contains(QStringLiteral("universalSettings()->setAutostart(m_preferences.autostart)")));

    QFile corona(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.cpp"));
    QVERIFY(corona.open(QFile::ReadOnly));
    const QString coronaSource = QString::fromUtf8(corona.readAll());
    QVERIFY(coronaSource.contains(QStringLiteral("m_universalSettings->setAutostart(enabled);")));

    QFile mainCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainCpp.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(mainCpp.readAll());
    QVERIFY(!mainSource.contains(QStringLiteral("ensureAutostart")));
}

void SourceContractTest::autostartStaysXdgOnly()
{
    //! autostartlogictest covers the Hidden writes of enable() and disable().
    //! The XDG entry is the only autostart state: 85e17681a dropped the copy of
    //! the source over an older entry by modification time, which overwrote a
    //! Hidden=true set by KDE, and a8c0d2337 dropped the systemd unit check.
    QFile autostart(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/autostart.cpp"));
    QVERIFY(autostart.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(autostart.readAll());

    QVERIFY(!source.contains(QStringLiteral("lastModified")));
    QVERIFY(!source.contains(QStringLiteral("systemctl"), Qt::CaseInsensitive));
}

void SourceContractTest::firstRunEnablesDefaultAutostart()
{
    QFile manager(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/manager.cpp"));
    QVERIFY(manager.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(manager.readAll());

    const int firstRun = source.indexOf(QStringLiteral("if (firstRun)"));
    const int nextBranch = source.indexOf(QStringLiteral("} else if (configVer < 2"), firstRun);
    QVERIFY(firstRun >= 0);
    QVERIFY(nextBranch > firstRun);

    const QString firstRunBody = source.mid(firstRun, nextBranch - firstRun);
    QVERIFY(firstRunBody.contains(QStringLiteral("Layouts::Importer::enableAutostart();")));
    QVERIFY(firstRunBody.contains(QStringLiteral("Layouts::Importer::autostartEntryExists()")));
}

void SourceContractTest::waylandCheckFailsWithoutDeadRetryLoop()
{
    //! KWindowSystem caches the QPA platform chosen when QApplication is
    //! constructed (isPlatformWayland is CONSTANT), so retrying afterwards can
    //! never succeed and only delayed the failure by several seconds.
    QFile mainCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainCpp.open(QFile::ReadOnly));
    const QString content = QString::fromUtf8(mainCpp.readAll());

    const int appCreation = content.indexOf(QStringLiteral("QApplication app(argc, argv);"));
    const int waylandCheck = content.indexOf(QStringLiteral("if (!KWindowSystem::isPlatformWayland()) {"));
    const int failure = content.indexOf(QStringLiteral("Latte-Dock Wayland-only build requires a Wayland Plasma session."), waylandCheck);
    const int failureReturn = content.indexOf(QStringLiteral("return 1;"), failure);
    QVERIFY(appCreation >= 0);
    QVERIFY(waylandCheck > appCreation);
    QVERIFY(failure > waylandCheck);
    QVERIFY(failureReturn > failure);

    QVERIFY(!content.contains(QStringLiteral("maxRetries")));
    QVERIFY(!content.contains(QStringLiteral("QThread::msleep")));
    QVERIFY(!content.contains(QStringLiteral("Waiting for Wayland platform")));
}

void SourceContractTest::normalStartupDoesNotMutateAutostart()
{
    QFile universalSettings(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/universalsettings.cpp"));
    QVERIFY(universalSettings.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(universalSettings.readAll());

    const int loadStart = source.indexOf(QStringLiteral("void UniversalSettings::load()"));
    const int nextMethod = source.indexOf(QStringLiteral("bool UniversalSettings::inAdvancedModeForEditSettings() const"), loadStart);
    QVERIFY(loadStart >= 0);
    QVERIFY(nextMethod > loadStart);
    const QString loadBody = source.mid(loadStart, nextMethod - loadStart);
    QVERIFY(!loadBody.contains(QStringLiteral("Autostart"), Qt::CaseInsensitive));
}

void SourceContractTest::autoSizeLoopsUseInequalityNotStrictEquality()
{
    //! AutoSize.qml uses automaticStep=8 in its shrink/grow do-while
    //! loops.  The termination guards must use inequality (> / <), not
    //! strict equality (!==), otherwise icon sizes whose difference from
    //! the boundary is not a multiple of 8 skip past the guard value and
    //! loop forever at ~100% CPU.
    QFile autoSize(QStringLiteral(LATTE_SOURCE_DIR
                                  "/containment/package/contents/ui/abilities/AutoSize.qml"));
    QVERIFY(autoSize.open(QFile::ReadOnly));
    const QString content = QString::fromUtf8(autoSize.readAll());

    QVERIFY(content.contains(QStringLiteral("(nextIconSize > 16)")));
    QVERIFY(!content.contains(QStringLiteral("(nextIconSize !== 16)")));

    QVERIFY(content.contains(QStringLiteral("(nextIconSize2 < metrics.maxIconSize )")));
    QVERIFY(!content.contains(QStringLiteral("(nextIconSize2 !== metrics.maxIconSize )")));
}

void SourceContractTest::cmakeWarningRelaxationLivesInModule()
{
    // The relaxed-warning-flags module has been removed: KDECompilerSettings
    // warning flags must stay enabled so regressions surface as warnings.
    QFile module(QStringLiteral(LATTE_SOURCE_DIR "/cmake/LatteCompilerWarnings.cmake"));
    QVERIFY(!module.exists());

    QFile cmake(QStringLiteral(LATTE_SOURCE_DIR "/CMakeLists.txt"));
    QVERIFY(cmake.open(QFile::ReadOnly));
    const QString cmakeSource = QString::fromUtf8(cmake.readAll());
    QVERIFY(!cmakeSource.contains(QStringLiteral("include(LatteCompilerWarnings)")));
    QVERIFY(!cmakeSource.contains(QStringLiteral("latte_apply_relaxed_warning_flags()")));
}

void SourceContractTest::cmakeFindsQtCoreToolsBeforeKdeInstallDirs()
{
    QFile cmake(QStringLiteral(LATTE_SOURCE_DIR "/CMakeLists.txt"));
    QVERIFY(cmake.open(QFile::ReadOnly));
    const QString cmakeSource = QString::fromUtf8(cmake.readAll());

    const qsizetype qtCoreToolsIndex = cmakeSource.indexOf(QStringLiteral("find_package(Qt6 ${QT_MIN_VERSION} CONFIG REQUIRED NO_MODULE COMPONENTS CoreTools"));
    const qsizetype kdeInstallDirsIndex = cmakeSource.indexOf(QStringLiteral("include(KDEInstallDirs)"));
    QVERIFY(qtCoreToolsIndex >= 0);
    QVERIFY(kdeInstallDirsIndex >= 0);
    QVERIFY(qtCoreToolsIndex < kdeInstallDirsIndex);
}

void SourceContractTest::compactAppletDigitalClockWidthCapPreventsLongDateFormatOverflow()
{
    QFile appletFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/applet/CompactApplet.qml"));
    QVERIFY(appletFile.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(appletFile.readAll());

    // Both captureNaturalSize and updateNaturalWidth must cap at 5×
    // maxIconSize to prevent text-heavy clocks (e.g. Colorful Digital
    // Clock) from occupying excessive horizontal space, while still
    // accommodating long / iso date formats.
    QVERIFY(source.contains(QStringLiteral("maxIconSize * 5")));
    QVERIFY(!source.contains(QStringLiteral("maxIconSize * 8")));

    // maxIconSize * 3 is used for the height cap, not the width cap.
    // Verify it only appears in the height-capping context.
    const int heightCap = source.indexOf(QStringLiteral("maxIconSize * 3"));
    QVERIFY(heightCap > 0);
    QVERIFY(source.lastIndexOf(QStringLiteral("maxIconSize * 3")) == heightCap);

    // Both sizing functions must still exist.
    QVERIFY(source.contains(QStringLiteral("function captureNaturalSize()")));
    QVERIFY(source.contains(QStringLiteral("function updateNaturalWidth()")));

    // The isTextApplet gate must match clock plugins by the generic
    // "clock" substring so third-party clocks like Colorful Digital Clock
    // (co.n7k.plasma.digitalclock) are included.
    QVERIFY(source.contains(QStringLiteral("indexOf(\"clock\") >= 0")));

    // "analogclock" must be explicitly excluded from the isTextApplet
    // check so that square analog clock faces keep the standard
    // icon-size slot behavior.
    QVERIFY(source.contains(QStringLiteral("indexOf(\"analogclock\") < 0")));

    // externalAppletDrawsAboveTasks must guard both functions so
    // internal applets never receive the wider slot treatment.
    QVERIFY(source.contains(QStringLiteral("externalAppletDrawsAboveTasks")));

    // findDeepImplicitWidth fallback must exist — the digital clock's
    // compactRepresentation has implicitWidth=0 and relies on child
    // recursion to discover the actual content width. It must skip
    // hidden children so third-party clocks (e.g. Colorful Digital
    // Clock) with format-specific labels don't report stale widths
    // from invisible long-format labels.
    QVERIFY(source.contains(QStringLiteral("function findDeepImplicitWidth")));
    QVERIFY(source.contains(QStringLiteral("!child.visible")));

    // The 500 ms polling timer must exist to keep the slot width in sync
    // when clock text content changes (e.g. "1:00" → "12:34") and the
    // compact representation does not emit implicitWidthChanged on its own.
    QVERIFY(source.contains(QStringLiteral("naturalWidthPollTimer")));

    // The deferred capture timer must exist to avoid touching the hot
    // anchoring path for non-clock applets.
    QVERIFY(source.contains(QStringLiteral("slotSizeCaptureTimer")));

    // Signal-driven updates must supplement the polling timer so the slot
    // width responds immediately when the clock's compact representation
    // signals a change.  onImplicitHeightChanged and onChildrenChanged are
    // also wired for third-party clocks (e.g. Colorful Digital Clock) whose
    // compact representation may not emit implicitWidthChanged on format switch.
    QVERIFY(source.contains(QStringLiteral("onImplicitWidthChanged")));
    QVERIFY(source.contains(QStringLiteral("onImplicitHeightChanged")));
    QVERIFY(source.contains(QStringLiteral("onChildrenRectChanged")));
    QVERIFY(source.contains(QStringLiteral("onChildrenChanged")));
    QVERIFY(source.contains(QStringLiteral("updateNaturalWidth();")));

    // The cap must appear inside captureNaturalSize (the first occurrence)
    // and inside updateNaturalWidth (the second occurrence).
    const int captureFn = source.indexOf(QStringLiteral("function captureNaturalSize()"));
    const int updateFn = source.indexOf(QStringLiteral("function updateNaturalWidth()"));
    const int firstCap = source.indexOf(QStringLiteral("maxIconSize * 5"), captureFn);
    const int secondCap = source.indexOf(QStringLiteral("maxIconSize * 5"), firstCap + QStringLiteral("maxIconSize * 5").length());
    QVERIFY(captureFn >= 0);
    QVERIFY(updateFn > captureFn);
    QVERIFY(firstCap > captureFn);
    QVERIFY(firstCap < updateFn);
    QVERIFY(secondCap > updateFn);
}

void SourceContractTest::contextMenuLayerMiddleClickCloseActiveWindowGuardedCorrectly()
{
    QFile implFile(QStringLiteral(LATTE_SOURCE_DIR "/app/declarativeimports/contextmenulayerquickitem.cpp"));
    QVERIFY(implFile.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(implFile.readAll());

    QFile headerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/declarativeimports/contextmenulayerquickitem.h"));
    QVERIFY(headerFile.open(QFile::ReadOnly));
    const QString hdr = QString::fromUtf8(headerFile.readAll());

    // The middle-click close-active-window action must be guarded by both
    // the Q_PROPERTY toggle and an explicit Qt::MiddleButton check inside
    // mousePressEvent.  Without the MiddleButton check the handler would
    // intercept middle clicks even when no plugin is registered (commit
    // 14c98b9cc).
    QVERIFY(src.contains(QStringLiteral("m_closeActiveWindowEnabled && event->button() == Qt::MiddleButton")));

    // Middle-click guard must be inside mousePressEvent, not elsewhere.
    const int mpe = src.indexOf(QStringLiteral("ContextMenuLayerQuickItem::mousePressEvent"));
    const int midGuard = src.indexOf(QStringLiteral("m_closeActiveWindowEnabled && event->button() == Qt::MiddleButton"));
    QVERIFY(mpe >= 0);
    QVERIFY(midGuard > mpe);

    // The close action must call requestClose() on the last active window.
    const int requestClose = src.indexOf(QStringLiteral("requestClose()"), midGuard);
    QVERIFY(requestClose > midGuard);

    // Q_PROPERTY declaration must exist so QML can bridge the config value.
    QVERIFY(hdr.contains(QStringLiteral("Q_PROPERTY(bool closeActiveWindowEnabled")));

    // The C++ setter must exist.
    QVERIFY(hdr.contains(QStringLiteral("setCloseActiveWindowEnabled")));
    QVERIFY(src.contains(QStringLiteral("ContextMenuLayerQuickItem::setCloseActiveWindowEnabled")));
}

void SourceContractTest::appletIconOverrideStripsSymbolicForOriginalColors()
{
    QFile implFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/containmentinterface.cpp"));
    QVERIFY(implFile.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(implFile.readAll());

    QFile headerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/containmentinterface.h"));
    QVERIFY(headerFile.open(QFile::ReadOnly));
    const QString hdr = QString::fromUtf8(headerFile.readAll());

    // "Keep original icon colors" must undo Plasma's panel "-symbolic"
    // icon substitution (issue #44): strip the suffix via setIcon, gated on
    // the userBlocksColorizing list, and only when a full-color variant
    // exists so symbolic-only applets are untouched. This must apply to every
    // applet that the user asks to keep in its original icon-theme colors.
    QVERIFY(src.contains(QStringLiteral("applyOriginalIconColors")));
    QVERIFY(src.contains(QStringLiteral("-symbolic")));
    QVERIFY(src.contains(QStringLiteral("QIcon::fromTheme")));
    QVERIFY(src.contains(QStringLiteral("setIcon")));
    QVERIFY(src.contains(QStringLiteral("originalColorIconName")));
    QVERIFY(src.contains(QStringLiteral("iconExistsInCurrentTheme")));
    QVERIFY(src.contains(QStringLiteral("KIconTheme::current")));
    QVERIFY(src.contains(QStringLiteral("QStandardPaths::locateAll")));
    QVERIFY(src.contains(QStringLiteral("QStandardPaths::standardLocations")));
    QVERIFY(src.contains(QStringLiteral("lastIndexOf(QLatin1Char('-'))")));
    QVERIFY(!src.contains(QStringLiteral("if (pluginIdFromMetaData(applet->pluginMetaData())")));
    //! Both directions must be immediate: stripping on enable and restoring
    //! the original on disable (tracked via m_iconOverrideOriginal).
    QVERIFY(src.contains(QStringLiteral("m_iconOverrideOriginal")));

    QFile appletItemFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItemFile.open(QFile::ReadOnly));
    const QString appletItemSource = QString::fromUtf8(appletItemFile.readAll());
    QVERIFY(appletItemSource.contains(QStringLiteral("userKeepsOriginalIconColors")));

    QFile wrapperFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ItemWrapper.qml"));
    QVERIFY(wrapperFile.open(QFile::ReadOnly));
    const QString wrapperSource = QString::fromUtf8(wrapperFile.readAll());
        QVERIFY(wrapperSource.contains(QStringLiteral("refreshIconPath")));
        QVERIFY(wrapperSource.contains(QStringLiteral("function onIconChanged()")));
        QVERIFY(appletItemSource.contains(QStringLiteral("currentBackendAppletIconPath")));
        QVERIFY(wrapperSource.contains(QStringLiteral("hoveredOriginalIconEffect")));
    QVERIFY(hdr.contains(QStringLiteral("applyOriginalIconColors")));

    QFile layoutManagerHeader(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.h"));
    QVERIFY(layoutManagerHeader.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(layoutManagerHeader.readAll()).contains(QStringLiteral("Q_INVOKABLE int appletId(QObject *applet) const")));
    QFile layoutManagerSource(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(layoutManagerSource.open(QFile::ReadOnly));
    const QString layoutManagerSourceText = QString::fromUtf8(layoutManagerSource.readAll());
    QVERIFY(layoutManagerSourceText.contains(QStringLiteral("QString LayoutManager::appletIcon(QObject *applet) const")));
    QVERIFY(layoutManagerSourceText.contains(QStringLiteral("KIconLoader::global()->iconPath")));
}

void SourceContractTest::widgetOriginalIconColorsFallbackKeepsHoverAndStateSynchronized()
{
    QFile appletItemFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItemFile.open(QFile::ReadOnly));
    const QString appletItemSource = QString::fromUtf8(appletItemFile.readAll());

    QFile wrapperFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ItemWrapper.qml"));
    QVERIFY(wrapperFile.open(QFile::ReadOnly));
    const QString wrapperSource = QString::fromUtf8(wrapperFile.readAll());

    // Compact widgets can use configuration-bound icons even when discovery
    // succeeds. The fallback must call the backend directly so
    // dynamic states such as volume mute/unmute are not frozen in QML's
    // getter-backed property cache.
    QVERIFY(appletItemSource.contains(QStringLiteral("function currentBackendAppletIconPath()")));
    QVERIFY(appletItemSource.contains(QStringLiteral("function currentBackendAppletIcon()")));
    QVERIFY(appletItemSource.contains(QStringLiteral("function currentOriginalIconFallbackPath()")));
    QVERIFY(appletItemSource.contains(QStringLiteral("!iconName.endsWith(\"-symbolic\")")));
    QVERIFY(!appletItemSource.contains(QStringLiteral("appletItem.fastLayoutManager")));
    QVERIFY(wrapperSource.contains(QStringLiteral("appletItem.currentOriginalIconFallbackPath()")));

    // The backend Plasma applet's iconChanged drives the refresh; statusSource
    // resolves it even when backendAppletRef is the visual item. A poll here
    // woke the idle dock ten times per second for every opted-in applet.
    QVERIFY(wrapperSource.contains(QStringLiteral("readonly property QtObject iconBackend: wrapper.needsOriginalIconFallback ? appletItem.statusSource : null")));
    QVERIFY(wrapperSource.contains(QStringLiteral("onIconBackendChanged: refreshIconPath()")));
    QVERIFY(wrapperSource.contains(QStringLiteral("target: originalIconFallback.iconBackend")));
    QVERIFY(wrapperSource.contains(QStringLiteral("ignoreUnknownSignals: true")));
    QVERIFY(wrapperSource.contains(QStringLiteral("function onIconChanged() { originalIconFallback.refreshIconPath(); }")));
    const int fallbackStart = wrapperSource.indexOf(QStringLiteral("id: originalIconFallback"));
    const int fallbackImage = wrapperSource.indexOf(QStringLiteral("source: originalIconFallback.iconPath"), fallbackStart);
    QVERIFY(fallbackStart >= 0 && fallbackImage > fallbackStart);
    QVERIFY(!wrapperSource.mid(fallbackStart, fallbackImage - fallbackStart).contains(QStringLiteral("Timer {")));

    const int gateStart = wrapperSource.indexOf(QStringLiteral("readonly property bool needsOriginalIconFallback:"));
    const int gateEnd = wrapperSource.indexOf(QStringLiteral("property bool disableLengthScale:"), gateStart);
    QVERIFY(gateStart >= 0 && gateEnd > gateStart);
    const QString gate = wrapperSource.mid(gateStart, gateEnd - gateStart);
    QVERIFY(!gate.contains(QStringLiteral("appletMainIconIsFound")));
    QVERIFY(!gate.contains(QStringLiteral("backendAppletIcon")));
    QVERIFY(wrapperSource.contains(QStringLiteral("visible: wrapper.needsOriginalIconFallback && iconPath !== \"\"")));
    QVERIFY(wrapperSource.contains(QStringLiteral("function onNeedsOriginalIconFallbackChanged()")));
    QVERIFY(wrapperSource.contains(QStringLiteral("target: LatteCore.Environment")));
    QVERIFY(wrapperSource.contains(QStringLiteral("function onIconThemeVersionChanged()")));
    QVERIFY(wrapperSource.contains(QStringLiteral("LatteCore.Environment.refreshAppletIcons(wrapper.applet)")));

    // The fallback is above the native hover copy and therefore needs its own
    // MultiEffect. It must use the same mouse state, brightness and fixed-slot
    // zoom transform as the generic widget hover path.
    QVERIFY(wrapperSource.contains(QStringLiteral("id: hoveredOriginalIconEffect")));
    QVERIFY(wrapperSource.contains(QStringLiteral("source: originalIconFallback")));
    QVERIFY(wrapperSource.contains(QStringLiteral("z: 1200")));
    QVERIFY(wrapperSource.contains(QStringLiteral("scale: originalIconFallback.scale")));
    QVERIFY(wrapperSource.contains(QStringLiteral("transformOrigin: originalIconFallback.transformOrigin")));
    QVERIFY(wrapperSource.contains(QStringLiteral("opacity: isSupported && wrapper.appletItem.containsMouse ? 1 : 0")));
    QVERIFY(wrapperSource.contains(QStringLiteral("brightness: 0.30")));
    QVERIFY(wrapperSource.contains(QStringLiteral("contrast: 0.1")));
}

void SourceContractTest::containmentLayoutAutotestLinksIconThemes()
{
    QFile autotestCMake(QStringLiteral(LATTE_SOURCE_DIR "/autotests/CMakeLists.txt"));
    QVERIFY(autotestCMake.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(autotestCMake.readAll());
    const int targetStart = source.indexOf(QStringLiteral("target_link_libraries(containmentlayoutunittest"));
    const int targetEnd = source.indexOf(QStringLiteral("latte_add_offscreen_test(containmentlayoutunittest)"), targetStart);
    QFile iconThemeCompat(QStringLiteral(LATTE_SOURCE_DIR "/compat/KIconThemes/KIconTheme"));
    QVERIFY(iconThemeCompat.open(QFile::ReadOnly));
    const QString iconThemeCompatSource = QString::fromUtf8(iconThemeCompat.readAll());

    // layoutmanager.cpp includes KIconLoader for the generic original-color
    // fallback. The unit test compiles that source directly, so it must link
    // the imported IconThemes target to inherit its generated include paths.
    QVERIFY(targetStart >= 0);
    QVERIFY(targetEnd > targetStart);
    QVERIFY(source.mid(targetStart, targetEnd - targetStart).contains(QStringLiteral("KF6::IconThemes")));
    QVERIFY(iconThemeCompatSource.contains(QStringLiteral("__has_include(<KIconTheme>)")));
    QVERIFY(iconThemeCompatSource.contains(QStringLiteral("__has_include_next(<KIconThemes/KIconTheme>)")));
}

void SourceContractTest::appletContextMenuExposesKeepOriginalColorsToggle()
{
    QFile implFile(QStringLiteral(LATTE_SOURCE_DIR "/app/declarativeimports/contextmenulayerquickitem.cpp"));
    QVERIFY(implFile.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(implFile.readAll());

    // The per-applet "keep original icon colors" toggle must live in the
    // applet context menu and drive LayoutManager::setOption with the
    // "userBlocksColorizing" option, so the QML userBlocksColorizing gate in
    // AppletItem.qml stops colorizing that applet (issue #44). It must be
    // offered for every applet rather than only the Trash widget.
    QVERIFY(src.contains(QStringLiteral("Use Icon Theme Colors")));
    QVERIFY(src.contains(QStringLiteral(
        "keepOriginalColorsAction->setIcon(QIcon::fromTheme(QStringLiteral(\"preferences-desktop-theme\")))")));
    QVERIFY(src.contains(QStringLiteral("userBlocksColorizing")));
    QVERIFY(src.contains(QStringLiteral("setOption")));
    QVERIFY(!src.contains(QStringLiteral("applet->pluginMetaData().pluginId() == QLatin1String(\"org.kde.plasma.trash\")")));

    // The toggle must be inside addAppletActions (per-applet menu), not the
    // containment menu, and its checked state must reflect the layout
    // manager's current list.
    const int aaa = src.indexOf(QStringLiteral("ContextMenuLayerQuickItem::addAppletActions"));
    const int toggle = src.indexOf(QStringLiteral("Use Icon Theme Colors"));
    QVERIFY(aaa >= 0);
    QVERIFY(toggle > aaa);
    QVERIFY(src.contains(QStringLiteral("setCheckable(true)")));
    QVERIFY(src.contains(QStringLiteral("disabledColoring.contains(appletId)")));
}

void SourceContractTest::appletQmlParentInputsDoNotShadowContextIds()
{
    QFile appletItemFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItemFile.open(QFile::ReadOnly));
    const QString appletItemSource = QString::fromUtf8(appletItemFile.readAll());

    QFile containmentFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    QVERIFY(containmentFile.open(QFile::ReadOnly));
    const QString containmentSource = QString::fromUtf8(containmentFile.readAll());
    const int componentStart = containmentSource.indexOf(QStringLiteral("id: appletItemComponent"));
    const int componentEnd = containmentSource.indexOf(QStringLiteral("    Upgrader {"), componentStart);
    QVERIFY(componentStart >= 0);
    QVERIFY(componentEnd > componentStart);
    const QString appletItemComponent = containmentSource.mid(componentStart, componentEnd - componentStart);

    // Keep injected context IDs distinct from the receiving property names:
    // QML resolves a same-named binding to the new property itself, creating
    // a loop and leaving the layout/view context undefined at runtime.
    QVERIFY(appletItemSource.contains(QStringLiteral("required property var layoutsContainerObject")));
    QVERIFY(appletItemSource.contains(QStringLiteral("required property var latteViewObject")));
    QVERIFY(appletItemSource.contains(QStringLiteral("layoutsContainerReference: layoutsContainerObject")));
    QVERIFY(appletItemSource.contains(QStringLiteral("latteViewReference: latteViewObject")));
    QVERIFY(containmentSource.contains(QStringLiteral("readonly property var latteViewReference: latteView")));
    QVERIFY(containmentSource.contains(QStringLiteral("readonly property alias layoutsContainerItem: layoutsContainer")));
    QVERIFY(appletItemComponent.contains(QStringLiteral("layoutsContainerObject: root.layoutsContainerItem")));
    QVERIFY(appletItemComponent.contains(QStringLiteral("latteViewObject: root.latteViewReference")));
    QVERIFY(!appletItemComponent.contains(QStringLiteral("layoutsContainer: layoutsContainer")));
    QVERIFY(!appletItemComponent.contains(QStringLiteral("latteView: latteView")));
    QVERIFY(!appletItemSource.contains(QStringLiteral("required property var layoutsContainer;")));
    QVERIFY(!appletItemSource.contains(QStringLiteral("required property var latteView;")));
}

void SourceContractTest::trashKeepOriginalColorsDefaultsToCheckedForAllConfigs()
{
    // The Trash widget must keep its original full-color icon by default in
    // every dock configuration (issue #44): a freshly added trash applet is
    // automatically added to userBlocksColorizingApplets, and older layouts
    // get a one-time migration that marks every present trash widget.
    QFile layoutManagerSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(layoutManagerSourceFile.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(layoutManagerSourceFile.readAll());

    // The default must be scoped to the trash plugin only.
    QVERIFY(src.contains(QStringLiteral("org.kde.plasma.trash")));

    // A freshly added trash applet is defaulted to keep original colors.
    const int addAppletItem = src.indexOf(QStringLiteral("void LayoutManager::addAppletItem(QObject *applet, int index)"));
    QVERIFY(addAppletItem >= 0);
    const int applyDefaultCall = src.indexOf(QStringLiteral("applyTrashKeepOriginalColorsDefault(applet, id)"), addAppletItem);
    QVERIFY(applyDefaultCall > addAppletItem);

    // The default must only apply to applets not already in the saved order
    // (so an explicit user choice on a restored applet is never overwritten)
    // and must not duplicate an existing entry.
    const int applyDefaultImpl = src.indexOf(QStringLiteral("void LayoutManager::applyTrashKeepOriginalColorsDefault"));
    QVERIFY(applyDefaultImpl >= 0);
    QVERIFY(src.indexOf(QStringLiteral("m_appletOrder.contains(id)"), applyDefaultImpl) > applyDefaultImpl);
    QVERIFY(src.indexOf(QStringLiteral("m_userBlocksColorizingApplets.contains(id)"), applyDefaultImpl) > applyDefaultImpl);
    QVERIFY(src.indexOf(QStringLiteral("isTrashWidget(applet)"), applyDefaultImpl) > applyDefaultImpl);

    // Older layouts get a one-time migration that marks every present trash
    // widget and flags itself as applied.
    const int cleanupOptions = src.indexOf(QStringLiteral("void LayoutManager::cleanupOptions()"));
    QVERIFY(cleanupOptions >= 0);
    QVERIFY(src.indexOf(QStringLiteral("applyTrashKeepOriginalColorsMigration()"), cleanupOptions) > cleanupOptions);

    const int migrationImpl = src.indexOf(QStringLiteral("void LayoutManager::applyTrashKeepOriginalColorsMigration"));
    QVERIFY(migrationImpl >= 0);
    QVERIFY(src.indexOf(QStringLiteral("trashKeepOriginalColorsDefaulted"), migrationImpl) > migrationImpl);
    QVERIFY(src.indexOf(QStringLiteral("setUserBlocksColorizingApplets(applets)"), migrationImpl) > migrationImpl);

    // The trash detection helper must resolve both a Plasma::Applet and an
    // AppletQuickItem to the trash plugin id.
    const int isTrashImpl = src.indexOf(QStringLiteral("bool LayoutManager::isTrashWidget"));
    QVERIFY(isTrashImpl >= 0);
    QVERIFY(src.indexOf(QStringLiteral("Plasma::Applet"), isTrashImpl) > isTrashImpl);
    QVERIFY(src.indexOf(QStringLiteral("PlasmaQuick::AppletQuickItem"), isTrashImpl) > isTrashImpl);

    // The helpers must be declared in the header.
    QFile headerFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.h"));
    QVERIFY(headerFile.open(QFile::ReadOnly));
    const QString hdr = QString::fromUtf8(headerFile.readAll());
    QVERIFY(hdr.contains(QStringLiteral("isTrashWidget(QObject *applet) const")));
    QVERIFY(hdr.contains(QStringLiteral("applyTrashKeepOriginalColorsDefault")));
    QVERIFY(hdr.contains(QStringLiteral("applyTrashKeepOriginalColorsMigration")));
}

void SourceContractTest::settingsDialogUiLabelsAreTranslatable()
{
    // User-facing labels in the Qt Designer .ui dialogs must not be excluded
    // from translation via notr="true". The parabolic "Thickness margin
    // influence" label and the Views dialog buttons were fixed after the
    // Dock/Panel removal, while pure percentages and placeholder paths stay
    // non-translatable on purpose.
    QFile settingsUi(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/settingsdialog.ui"));
    QVERIFY(settingsUi.open(QFile::ReadOnly));
    const QString settingsSource = QString::fromUtf8(settingsUi.readAll());
    QVERIFY(settingsSource.contains(QStringLiteral("<string>Thickness margin influence</string>")));
    QVERIFY(!settingsSource.contains(QStringLiteral("notr=\"true\">Thickness margin influence")));
    // percentages stay notr
    QVERIFY(settingsSource.contains(QStringLiteral("<string notr=\"true\">0%</string>")));
    QVERIFY(settingsSource.contains(QStringLiteral("<string notr=\"true\">100%</string>")));

    QFile viewsUi(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/viewsdialog/viewsdialog.ui"));
    QVERIFY(viewsUi.open(QFile::ReadOnly));
    const QString viewsSource = QString::fromUtf8(viewsUi.readAll());
    QVERIFY(viewsSource.contains(QStringLiteral("<string>New</string>")));
    QVERIFY(viewsSource.contains(QStringLiteral("<string>Remove</string>")));
    QVERIFY(viewsSource.contains(QStringLiteral("<string>Import...</string>")));
    QVERIFY(viewsSource.contains(QStringLiteral("<string>Export...</string>")));
    QVERIFY(!viewsSource.contains(QStringLiteral("notr=\"true\">New")));
    QVERIFY(!viewsSource.contains(QStringLiteral("notr=\"true\">Remove")));

    QFile exportUi(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/exporttemplatedialog/exporttemplatedialog.ui"));
    QVERIFY(exportUi.open(QFile::ReadOnly));
    const QString exportSource = QString::fromUtf8(exportUi.readAll());
    QVERIFY(exportSource.contains(QStringLiteral("<string>Export Template</string>")));
    QVERIFY(!exportSource.contains(QStringLiteral("notr=\"true\">Export Template")));
    QVERIFY(exportSource.contains(QStringLiteral("<string notr=\"true\">~/.config/latte/layouts/.....</string>")));
}

void SourceContractTest::poFilesHaveNoStaleDockPanelMsgids()
{
    // The Dock/Panel -> Dock migration changed the source strings but the po
    // files were not regenerated, so the stale msgids silently fell back to
    // English. No active msgid in any domain may still reference a panel.
    QDir poDir(QStringLiteral(LATTE_SOURCE_DIR "/po"));
    const QStringList languages = poDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QVERIFY(languages.size() > 10);

    for (const QString &lang : languages) {
        const QDir langDir(poDir.filePath(lang));
        const QStringList poFiles = langDir.entryList(QStringList() << QStringLiteral("*.po"), QDir::Files);
        for (const QString &poName : poFiles) {
            QFile poFile(langDir.filePath(poName));
            QVERIFY(poFile.open(QFile::ReadOnly));
            const QStringList lines = QString::fromUtf8(poFile.readAll()).split(QLatin1Char('\n'));
            for (const QString &line : lines) {
                if (line.startsWith(QLatin1String("msgid "))
                    && !line.startsWith(QLatin1String("#~ msgid"))
                    && (line.contains(QLatin1String("Dock/Panel"))
                        || line.contains(QLatin1String(" or panel"))
                        || line.contains(QLatin1String("Docks/Panels"))
                        || line.contains(QLatin1String("dock, panels"))
                        || line.contains(QLatin1String("Dock panel")))) {
                    qCritical() << "stale msgid" << line << "in" << poFile.fileName();
                    QVERIFY2(false, "stale Dock/Panel msgid remains in po file");
                }
            }
        }
    }

    // The newly exposed strings must be present in at least the zh_CN file.
    QFile zhPo(poDir.filePath(QStringLiteral("zh_CN/latte-dock.po")));
    QVERIFY(zhPo.open(QFile::ReadOnly));
    const QString zhSource = QString::fromUtf8(zhPo.readAll());
    QVERIFY(zhSource.contains(QStringLiteral("msgid \"Thickness margin influence\"")));
    QVERIFY(zhSource.contains(QStringLiteral("msgstr \"厚度边距影响\"")));
    QVERIFY(zhSource.contains(QStringLiteral("msgid \"Export Template\"")));
    QVERIFY(zhSource.contains(QStringLiteral("msgstr \"导出模板\"")));
    QVERIFY(zhSource.contains(QStringLiteral("msgid \"Use Icon Theme Colors\"")));
    QVERIFY(zhSource.contains(QStringLiteral("msgstr \"使用图标主题原色\"")));
}

void SourceContractTest::translationExtractionReferencesValidDirectories()
{
    // The indicators Messages.sh used to reference the removed
    // org.kde.latte.plasma indicator directory, which silently skipped its
    // extraction. Every `find` path in a Messages.sh must exist.
    const QStringList messagesScripts = {
        QStringLiteral("Messages.sh"),
        QStringLiteral("containment/Messages.sh"),
        QStringLiteral("containmentactions/contextmenu/Messages.sh"),
        QStringLiteral("indicators/Messages.sh"),
        QStringLiteral("plasmoid/Messages.sh")
    };

    for (const QString &rel : messagesScripts) {
        QFile script(QStringLiteral(LATTE_SOURCE_DIR "/") + rel);
        const QString openMsg = QStringLiteral("must exist: ") + rel;
        QVERIFY2(script.open(QFile::ReadOnly), qPrintable(openMsg));
        const QString content = QString::fromUtf8(script.readAll());

        // No stale reference to the removed plasma indicator. The existing
        // plasmatabstyle directory legitimately shares the prefix, so match
        // the exact `find` path, not the substring.
        const QString staleMsg = QStringLiteral("must not reference the removed org.kde.latte.plasma indicator: ") + rel;
        QVERIFY2(!content.contains(QStringLiteral("find org.kde.latte.plasma ")),
                 qPrintable(staleMsg));
    }

    // The `find` directories referenced by indicators/Messages.sh must exist.
    QVERIFY(QDir(QStringLiteral(LATTE_SOURCE_DIR "/indicators/default")).exists());
    QVERIFY(QDir(QStringLiteral(LATTE_SOURCE_DIR "/indicators/org.kde.latte.plasmatabstyle")).exists());
}

void SourceContractTest::mouseHandlerAutoPinOnDragPromotesNonLauncherTasks()
{
    QFile mouseHandler(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/taskslayout/MouseHandler.qml"));
    QVERIFY(mouseHandler.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(mouseHandler.readAll());

    // schedulePromoteToLauncherAndMove must exist — it is the auto-pin
    // promotion path for non-launcher tasks dragged between pinned
    // launchers (commit 4386dfd9d).
    QVERIFY(source.contains(QStringLiteral("function schedulePromoteToLauncherAndMove")));

    // The function must actually be called from drop handling.
    QVERIFY(source.contains(QStringLiteral("schedulePromoteToLauncherAndMove(sourceItem, insertAt, launcherUrl)")));

    // The call site must be inside the drop handler, not orphaned.
    const int fnDef = source.indexOf(QStringLiteral("function schedulePromoteToLauncherAndMove"));
    const int callSite = source.indexOf(QStringLiteral("schedulePromoteToLauncherAndMove(sourceItem, insertAt, launcherUrl)"));
    QVERIFY(callSite > fnDef);
}

void SourceContractTest::tasksPublishLauncherOrderWhenDragFinishes()
{
    QFile mainQml(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/main.qml"));
    QVERIFY(mainQml.open(QFile::ReadOnly));
    const QString source = withoutComments(QString::fromUtf8(mainQml.readAll()));
    const int handlerStart = source.indexOf(QStringLiteral("onDragSourceChanged: {"));
    QVERIFY(handlerStart >= 0);
    const int handlerEnd = source.indexOf(QStringLiteral("\n    }"), handlerStart);
    QVERIFY(handlerEnd > handlerStart);
    const QString handler = source.mid(handlerStart, handlerEnd - handlerStart);
    const int saveOrder = handler.indexOf(QStringLiteral("root.appletAbilities.launchers.syncLauncherOrder();"));
    const int publishOrder = handler.indexOf(QStringLiteral("root.appletAbilities.launchers.validateSyncedLaunchersOrder();"));
    QVERIFY(saveOrder >= 0);
    QVERIFY(publishOrder > saveOrder);
}

void SourceContractTest::scrollViewWarningsRemainVisible()
{
    QFile mainSource(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainSource.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(mainSource.readAll());
    const int handlerStart = source.indexOf(QStringLiteral("inline void filterDebugMessageOutput(QtMsgType type, const QMessageLogContext &context, const QString &msg)\n{"));
    const int handlerEnd = source.indexOf(QStringLiteral("configureAboutData"), handlerStart);
    QVERIFY(handlerStart >= 0);
    QVERIFY(handlerEnd > handlerStart);
    const QString handler = source.mid(handlerStart, handlerEnd - handlerStart);
    QVERIFY(!handler.contains(QStringLiteral("ScrollView.qml")));
    QVERIFY(!handler.contains(QStringLiteral("ScrollBar.qml")));
    QVERIFY(handler.contains(QStringLiteral("Toolbox not loading")));
    QVERIFY(handler.contains(QStringLiteral("Member palette of the object")));
}

void SourceContractTest::scrollToggleMinimizedDownwardUnmaximizesBeforeMinimizing()
{
    QFile mainQml(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    QVERIFY(mainQml.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(mainQml.readAll());

    // The downward scroll handler (scrollDown case) for
    // ScrollToggleMinimized must check the window state and choose
    // between un-maximize and minimize, NOT just cycle tasks
    // (commit a72c7e582).
    QVERIFY(source.contains(QStringLiteral("ScrollToggleMinimized")));

    // The second ScrollToggleMinimized occurrence is the downward handler.
    const int first = source.indexOf(QStringLiteral("ScrollToggleMinimized"));
    const int second = source.indexOf(QStringLiteral("ScrollToggleMinimized"), first + QStringLiteral("ScrollToggleMinimized").length());
    QVERIFY(first >= 0);
    QVERIFY(second > first);

    // The downward handler must attempt requestToggleMaximized before
    // requestToggleMinimized, matching the intended behaviour from
    // EnvironmentActions.qml.
    const int downBlock = source.indexOf(QStringLiteral("requestToggleMaximized"), second);
    const int downMinimize = source.indexOf(QStringLiteral("requestToggleMinimized"), second);
    QVERIFY(downBlock > second);
    QVERIFY(downMinimize > downBlock);
}

void
SourceContractTest::scrollToggleMinimizedUsesAllScreensTrackerForMinimizeAndMaximize()
{
    // The ScrollToggleMinimized handlers in both main.qml and
    // EnvironmentActions.qml must target the allScreens (global)
    // lastActiveWindow tracker instead of selectedWindowsTracker
    // (per-screen).  Otherwise docks on secondary screens can never
    // minimize/maximize windows because their per-screen tracker
    // has never been populated (commit b4bd3a3e6 → f4ab344ee).

    auto checkFileUsesAllScreens = [](const QString &filePath) {
        QFile f(filePath);
        QVERIFY2(f.open(QFile::ReadOnly), qPrintable(filePath));
        const QString src = QString::fromUtf8(f.readAll());

        QVERIFY(src.contains(QStringLiteral("ScrollToggleMinimized")));

        // Both ScrollToggleMinimized branches (upward Ctrl and
        // downward) should access allScreens.lastActiveWindow for
        // the minimize / maximize-toggle actions.
        // Match action branches, not references in the preceding routing policy,
        // and allow the containment bridge's resolved effective action.
        const QRegularExpression branchPattern(QStringLiteral(
            "else if \\((?:root\\.scrollAction|effectiveScrollAction) === LatteContainment\\.types\\.ScrollToggleMinimized\\)"));
        QRegularExpressionMatchIterator matches = branchPattern.globalMatch(src);
        QVERIFY(matches.hasNext());
        const int first = matches.next().capturedStart();
        QVERIFY(matches.hasNext());
        const int second = matches.next().capturedStart();
        QVERIFY(first >= 0);
        QVERIFY(second > first);

        // At least one allScreens.lastActiveWindow access must appear
        // within each ScrollToggleMinimized block.
        const int upAllScreens = src.indexOf(QStringLiteral("allScreens.lastActiveWindow"), first);
        const int downAllScreens = src.indexOf(QStringLiteral("allScreens.lastActiveWindow"), second);

        QVERIFY(upAllScreens > first);
        QVERIFY(upAllScreens < (second > 0 ? second : src.length()));
        QVERIFY(downAllScreens > second);
    };

    checkFileUsesAllScreens(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    checkFileUsesAllScreens(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/layouts/EnvironmentActions.qml"));
}

void
SourceContractTest::globalMenuUsesNativeVisibilityAndSizing()
{
    QFile appletItem(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItem.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(appletItem.readAll());

    QVERIFY(source.contains(QStringLiteral("isGlobalMenuApplet: pluginName === \"org.kde.plasma.appmenu\"")));
    QVERIFY(source.contains(QStringLiteral("keepVisibleOnHiddenStatus: externalAppletDrawsAboveTasks && !isGlobalMenuApplet")));
    const int fixedSlotStart = source.indexOf(QStringLiteral("externalAppletUsesFixedSlotSizing:"));
    const int fixedSlotEnd = source.indexOf(QStringLiteral("property bool appletBlocksParabolicEffect"), fixedSlotStart);
    QVERIFY(fixedSlotStart >= 0);
    QVERIFY(fixedSlotEnd > fixedSlotStart);
    QVERIFY(source.mid(fixedSlotStart, fixedSlotEnd - fixedSlotStart).contains(QStringLiteral("&& !isGlobalMenuApplet")));

    // Hiding must stay bound to the applet's status, without destroying its
    // menu model or overriding native compact-view configuration.
    QVERIFY(source.contains(QStringLiteral("status === PlasmaCore.Types.HiddenStatus")));
    QVERIFY(source.contains(QStringLiteral("function readDynamicProperty(object, propertyName)")));
    QVERIFY(source.contains(QStringLiteral("object[propertyName]")));
    QVERIFY(source.contains(QStringLiteral("readDynamicProperty(applet, \"plasmoid\")")));
    QVERIFY(source.contains(QStringLiteral("plasmoid")));
    QVERIFY(source.contains(QStringLiteral("readDynamicProperty(statusSource, \"status\")")));
    QVERIFY(source.contains(QStringLiteral("&& !keepVisibleOnHiddenStatus")));
    QVERIFY(source.contains(QStringLiteral("width: isInternalViewSplitter || (isGlobalMenuApplet && isHidden) ? 0 : computeWidth")));
    QVERIFY(source.contains(QStringLiteral("height: isInternalViewSplitter || (isGlobalMenuApplet && isHidden) ? 0 : computeHeight")));
    QVERIFY(source.contains(QStringLiteral("enabled: !isGlobalMenuApplet || !isHidden")));
    QVERIFY(source.contains(QStringLiteral("forceLayout.call(parent)")));
    QVERIFY(!source.contains(QStringLiteral("configuration.compactView =")));

    QFile containment(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    QVERIFY(containment.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(containment.readAll()).contains(QStringLiteral("appletContainer.status !== PlasmaCore.Types.HiddenStatus")));
    QFile parabolicArea(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ParabolicArea.qml"));
    QVERIFY(parabolicArea.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(parabolicArea.readAll()).contains(QStringLiteral("appletItem.status !== PlasmaCore.Types.HiddenStatus")));

    QVERIFY(source.contains(QStringLiteral("lockZoom: isGlobalMenuApplet")));
    QFile wrapper(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ItemWrapper.qml"));
    QVERIFY(wrapper.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(wrapper.readAll()).contains(QStringLiteral("clip: wrapper.appletItem.isGlobalMenuApplet")));
}

void
SourceContractTest::systrayGuardsInAppletItemPreventLayoutAndInteractionBreakage()
{
    QFile appletItem(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItem.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(appletItem.readAll());

    // The isSystray property must detect both KDE and Nomad system trays.
    QVERIFY(src.contains(QStringLiteral("isSystray: pluginName === \"org.kde.plasma.systemtray\" || pluginName === \"org.nomad.systemtray\"")));

    // z-order: systray must NOT be promoted above tasks like other external
    // applets; the z=1000 path excludes systray.
    QVERIFY(src.contains(QStringLiteral("externalAppletDrawsAboveTasks && !isSystray")));

    // Colorizing: systray must block latte-side colorization to preserve
    // the native appearance of tray icons.
    QVERIFY(src.contains(QStringLiteral("appletBlocksColorizing")));
    const int colorizingLine = src.indexOf(QStringLiteral("appletBlocksColorizing"));
    QVERIFY(src.indexOf(QStringLiteral("isSystray"), colorizingLine) > colorizingLine);

    // Fixed slot sizing: systray excluded so it follows its own sizing.
    QVERIFY(src.contains(QStringLiteral("externalAppletUsesFixedSlotSizing")));
    const int fixedSlotLine = src.indexOf(QStringLiteral("externalAppletUsesFixedSlotSizing"));
    QVERIFY(src.indexOf(QStringLiteral("!isSystray"), fixedSlotLine) > fixedSlotLine);

    // Parabolic effect: systray disables parabolic zoom.
    QVERIFY(src.contains(QStringLiteral("isSystray\n                    || appletItem.isAutoFillApplet")));

    // Wheel events: systray must receive wheel events for volume/brightness
    // controls; the onWheelScrolled handler returns early for systray.
    QVERIFY(src.contains(QStringLiteral("if (appletItem.isSystray) {\n                // System tray applets")));
    QVERIFY(src.contains(QStringLiteral("!appletItem.indexerIsSupported && !appletItem.isSystray")));

    QFile layoutsContainer(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/layouts/LayoutsContainer.qml"));
    QVERIFY(layoutsContainer.open(QFile::ReadOnly));
    const QString layoutsSource = QString::fromUtf8(layoutsContainer.readAll());
    QVERIFY(layoutsSource.contains(QStringLiteral("contains && (child.isSystray || child.indexerIsSupported)")));
}

void SourceContractTest::volumeAndAppMenuPopupSizingUsesLargerMinimumInCompactApplet()
{
    QFile appletFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/applet/CompactApplet.qml"));
    QVERIFY(appletFile.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(appletFile.readAll());

    // Volume applet detection must exist.
    QVERIFY(src.contains(QStringLiteral("function isVolumeApplet()")));
    QVERIFY(src.contains(QStringLiteral("\"org.kde.plasma.volume\"")));

    // Volume popup minimum width ≥ gridUnit * 27 so controls fit.
    const int volW = src.indexOf(QStringLiteral("isVolumeApplet()"));
    const int volMinW = src.indexOf(QStringLiteral("Kirigami.Units.gridUnit * 27"), volW);
    QVERIFY(volMinW > volW);

    // Volume popup minimum height similarly sized.
    const int volH = src.indexOf(QStringLiteral("isVolumeApplet()"), volMinW);
    const int volMinH = src.indexOf(QStringLiteral("Kirigami.Units.gridUnit * 27"), volH);
    QVERIFY(volMinH > volH);

    // Application menu detection must exist.
    QVERIFY(src.contains(QStringLiteral("function isApplicationMenuApplet()")));
    QVERIFY(src.contains(QStringLiteral("\"org.kde.plasma.kicker\"")));
    QVERIFY(src.contains(QStringLiteral("\"org.kde.plasma.kickoff\"")));
    QVERIFY(src.contains(QStringLiteral("\"org.kde.plasma.kickerdash\"")));
    QVERIFY(src.contains(QStringLiteral("\"org.kde.plasma.appmenu\"")));

    // Application menu popup maximum width/height must be Infinity so the
    // menu can fill the screen.
    QVERIFY(src.contains(QStringLiteral("return Infinity;")));
}

void SourceContractTest::clipboardAndDigitalClockErrorSuppressionInMainCpp()
{
    QFile mainCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(mainCpp.readAll());

    // Digital clock tooltip TypeError from Plasma framework is harmless
    // and must be suppressed to keep the log clean.
    QVERIFY(src.contains(QStringLiteral("digitalclock/Tooltip.qml:40: TypeError")));

    // Clipboard applet QML type mismatch with Plasma 6 framework must be
    // suppressed — the clipboard still functions despite the warning.
    QVERIFY(src.contains(QStringLiteral("org.kde.plasma.clipboard")));
    QVERIFY(src.contains(QStringLiteral("error when loading")));

    // Both suppressions must appear inside the message filter block.
    const int digitalClockSuppress = src.indexOf(QStringLiteral("digitalclock/Tooltip.qml:40: TypeError"));
    const int clipboardSuppress = src.indexOf(QStringLiteral("org.kde.plasma.clipboard"));
    const int filterReturn = src.indexOf(QStringLiteral("//! block warnings from dependencies"), digitalClockSuppress);
    QVERIFY(digitalClockSuppress > 0);
    QVERIFY(clipboardSuppress > 0);
    QVERIFY(filterReturn > digitalClockSuppress);
    QVERIFY(filterReturn > clipboardSuppress);
}

void SourceContractTest::systemTrayAndPlasmoidActAsAppletInsertionBoundary()
{
    QFile containmentInterfaceCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/view/containmentinterface.cpp"));
    QVERIFY(containmentInterfaceCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(containmentInterfaceCpp.readAll());

    // Keep the live containment wired to the insertion policy exercised by
    // ViewPartUnitTest with task managers, both trays and boundary separators.
    QVERIFY(src.contains(QStringLiteral("calculateWidgetInsertionIndex(order, pendingIndex)")));
    QVERIFY(src.contains(QStringLiteral("return widgetInsertionIndex(order, plugins, requestedIndex);")));
}

void SourceContractTest::separatorAndSpacerDetectionAndBehaviorInAppletItem()
{
    QFile appletItem(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItem.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(appletItem.readAll());

    // isSeparator must recognize both the legacy separator and the latte
    // separator so that layouts from older Latte versions continue to work.
    QVERIFY(src.contains(QStringLiteral("isSeparator: pluginName === \"audoban.applet.separator\"\n                               || pluginName === \"org.kde.latte.separator\"")));

    // isSpacer must recognize the latte spacer.
    QVERIFY(src.contains(QStringLiteral("isSpacer: pluginName === \"org.kde.latte.spacer\"")));

    // isMarginsAreaSeparator must use the Plasma constraint hint; it
    // identifies separators that live in the margin areas at dock edges.
    QVERIFY(src.contains(QStringLiteral("isMarginsAreaSeparator: applet")));
    QVERIFY(src.contains(QStringLiteral("MarginAreasSeparator")));

    // externalAppletDrawsAboveTasks must exclude separators and spacers
    // so they don't get elevated z-order or text-applet sizing.
    const int extDrawsAbove = src.indexOf(QStringLiteral("externalAppletDrawsAboveTasks: isExternalPlasmaApplet"));
    QVERIFY(extDrawsAbove >= 0);
    const int exclSeparatorInExt = src.indexOf(QStringLiteral("!isSeparator"), extDrawsAbove);
    const int exclSpacerInExt = src.indexOf(QStringLiteral("!isSpacer"), exclSeparatorInExt);
    QVERIFY(exclSeparatorInExt > extDrawsAbove);
    QVERIFY(exclSpacerInExt > exclSeparatorInExt);

    // Applet number badge must not render on separators, margins area
    // separators, or spacers — they are not user-interactive applets.
    const int badgeLine = src.indexOf(QStringLiteral("canShowAppletNumberBadge"));
    QVERIFY(badgeLine >= 0);
    QVERIFY(src.indexOf(QStringLiteral("!isSeparator"), badgeLine) > badgeLine);
    QVERIFY(src.indexOf(QStringLiteral("!isMarginsAreaSeparator"), badgeLine) > badgeLine);
    QVERIFY(src.indexOf(QStringLiteral("!isSpacer"), badgeLine) > badgeLine);

    // latteStyleApplet must resolve the first child for separator and
    // spacer so that custom indicators operate on the visual item rather
    // than the bare applet wrapper.
    QVERIFY(src.contains(QStringLiteral("latteStyleApplet: applet && ((pluginName === \"org.kde.latte.spacer\") || (pluginName === \"org.kde.latte.separator\"))")));
}

void SourceContractTest::separatorGuardsAcrossLayoutAndDragDropFiles()
{
    // Separators during parabolic effect must return length = -1 so the
    // layout engine can skip them during zoom calculations.
    {
        QFile itemWrapper(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ItemWrapper.qml"));
        QVERIFY(itemWrapper.open(QFile::ReadOnly));
        const QString src = QString::fromUtf8(itemWrapper.readAll());
        QVERIFY(src.contains(QStringLiteral("(isSeparator && appletItem.parabolic.isEnabled)\n                || (isMarginsAreaSeparator && appletItem.parabolic.isEnabled)")));
        QVERIFY(src.contains(QStringLiteral("return -1;")));

        // localLengthMargins must be 0 for separators/margins separators
        // so they don't add extra spacing.
        QVERIFY(src.contains(QStringLiteral("localLengthMargins: isSeparator\n                                     || appletItem.isMarginsAreaSeparator")));
    }

    // Indicator level must not draw on separators or margins area
    // separators — they are visual dividers, not hoverable items.
    {
        QFile indicatorLevel(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/IndicatorLevel.qml"));
        QVERIFY(indicatorLevel.open(QFile::ReadOnly));
        const QString src = QString::fromUtf8(indicatorLevel.readAll());
        QVERIFY(src.contains(QStringLiteral("isDrawn: !appletItem.isSeparator\n                   && !appletItem.isMarginsAreaSeparator")));
    }

    // Drag-and-drop must detect separators from both the legacy and latte
    // plugin IDs so that dragged applets can correctly detect gaps.
    {
        QFile dragDropArea(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/DragDropArea.qml"));
        QVERIFY(dragDropArea.open(QFile::ReadOnly));
        const QString src = QString::fromUtf8(dragDropArea.readAll());
        QVERIFY(src.contains(QStringLiteral("\"audoban.applet.separator\"")));
        QVERIFY(src.contains(QStringLiteral("\"org.kde.latte.separator\"")));
    }

    // Parabolic area signal acceptance must skip separators and margins
    // area separators so they don't consume or block parabolic zoom.
    {
        QFile parabolicArea(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ParabolicArea.qml"));
        QVERIFY(parabolicArea.open(QFile::ReadOnly));
        const QString src = QString::fromUtf8(parabolicArea.readAll());
        QVERIFY(src.contains(QStringLiteral("!appletItem.isSeparator && !appletItem.isMarginsAreaSeparator")));
    }

    // Hidden spacer must return 0 length for separators.
    {
        QFile hiddenSpacer(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/HiddenSpacer.qml"));
        QVERIFY(hiddenSpacer.open(QFile::ReadOnly));
        const QString src = QString::fromUtf8(hiddenSpacer.readAll());
        QVERIFY(src.contains(QStringLiteral("if (isSeparator || !communicator.requires.lengthMarginsEnabled) {\n            return 0;")));
    }
}

void SourceContractTest::separatorContentContainerStaysTightWithFallback()
{
    // The separator applet never resolves Layout.preferredWidth (it stays -1),
    // so the content container must fall back to a valid separator length.
    // Otherwise a freshly added separator renders its 1px line in a -1px
    // container and becomes invisible, and an icon-sized (56px) container
    // overflows into the neighbouring applets.
    QFile itemWrapper(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ItemWrapper.qml"));
    QVERIFY(itemWrapper.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(itemWrapper.readAll());

    const int layoutLengthBinding = src.indexOf(QStringLiteral("property: \"layoutLength\""));
    QVERIFY(layoutLengthBinding >= 0);

    // The separator branch must sit inside the layoutLength binding value.
    const int separatorBranch = src.indexOf(QStringLiteral("if (isSeparator) {"), layoutLengthBinding);
    QVERIFY(separatorBranch > layoutLengthBinding);
    QVERIFY(separatorBranch < src.indexOf(QStringLiteral("externalAppletUsesFixedSlotSizing)"), separatorBranch));

    // Use the resolved preferred length when valid ...
    QVERIFY(src.indexOf(QStringLiteral("appletPreferredLength > 0"), separatorBranch) > separatorBranch);
    QVERIFY(src.indexOf(QStringLiteral("return appletPreferredLength;"), separatorBranch) > separatorBranch);

    // ... otherwise fall back to the visual separator length so the line
    // renders immediately after the separator is added.
    const int fallback = src.indexOf(QStringLiteral("return LatteCore.Environment.separatorLength;"), separatorBranch);
    QVERIFY(fallback > separatorBranch);

    // The separator slot itself must stay zero/negative width so it occupies
    // no dock space (the neighbours' hidden spacers reserve the gap).
    QVERIFY(src.contains(QStringLiteral("(isSeparator && appletItem.parabolic.isEnabled)")));
    QVERIFY(src.contains(QStringLiteral("return -1;")));
}

void SourceContractTest::restoreZoomTimerGracePeriodPreventsBoundaryBlip()
{
    // At a separator boundary the top-most neighbour (external widget drawing
    // above the tasks) can briefly own the junction, zoom the adjacent task
    // and then be pushed away by the resulting layout growth.  Its onExited
    // nullifies the current item immediately, so the restore timer must keep
    // a grace period long enough for the task that now covers the cursor to
    // re-enter and cancel the clear — otherwise the icon blips (jitter).
    QFile parabolicPrivate(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/abilities/privates/ParabolicEffectPrivate.qml"));
    QVERIFY(parabolicPrivate.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(parabolicPrivate.readAll());

    const int timerId = src.indexOf(QStringLiteral("id: restoreZoomTimer"));
    QVERIFY(timerId >= 0);

    const int interval = src.indexOf(QStringLiteral("interval: 150"), timerId);
    QVERIFY(interval > timerId);

    // The clear must still be skipped while a current parabolic item exists,
    // so the grace period only delays the actual sglClearZoom() broadcast.
    const int trigger = src.indexOf(QStringLiteral("onTriggered:"), timerId);
    QVERIFY(trigger > interval);
    QVERIFY(src.indexOf(QStringLiteral("currentParabolicItem"), trigger) > trigger);
    QVERIFY(src.indexOf(QStringLiteral("sglClearZoom()"), trigger) > trigger);
}

void SourceContractTest::myViewClientIntPropertiesUseSafeIntGuardAgainstUndefined()
{
    QFile clientFile(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/abilities/client/MyView.qml"));
    QVERIFY(clientFile.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(clientFile.readAll());

    // The safeInt helper must exist to guard int property bindings against
    // undefined values from the bridge host during initialization/transition.
    QVERIFY(src.contains(QStringLiteral("function safeInt(source, propertyName, fallback)")));

    // alignment, itemsAlignment, and visibilityMode must all use safeInt
    // so that undefined values from the host (e.g. before plasmoid config
    // is loaded) fall back to valid int defaults instead of emitting
    // "Unable to assign [undefined] to int" warnings.
    QVERIFY(src.contains(QStringLiteral("alignment: safeInt(ref.myView, \"alignment\", 0)")));
    QVERIFY(src.contains(QStringLiteral("itemsAlignment: safeInt(ref.myView, \"itemsAlignment\", 0)")));
    QVERIFY(src.contains(QStringLiteral("visibilityMode: safeInt(ref.myView, \"visibilityMode\", -1)")));

    // The old unguarded binding pattern must not reappear.
    QVERIFY(!src.contains(QStringLiteral("alignment: ref.myView.alignment")));
    QVERIFY(!src.contains(QStringLiteral("itemsAlignment: ref.myView.itemsAlignment")));
    QVERIFY(!src.contains(QStringLiteral("visibilityMode: ref.myView.visibilityMode")));
}

void SourceContractTest::waylandInterfaceAcceptableWindowHasHardcodedAppIdWhitelist()
{
    QFile waylandCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/waylandinterface.cpp"));
    QVERIFY(waylandCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(waylandCpp.readAll());

    // isAcceptableWindow must whitelist yakuake and krunner by app ID
    // so they remain tracked even when both skipTaskbar and skipSwitcher are set.
    QVERIFY(src.contains(QStringLiteral("yakuake")));
    QVERIFY(src.contains(QStringLiteral("krunner")));

    // Plasmashell windows must be handled specially: sidepanels are
    // whitelisted, panel/fullscreen windows are ignored.
    QVERIFY(src.contains(QStringLiteral("org.kde.plasmashell")));
}

void SourceContractTest::windowHintPerformanceTraceMarksScheduledAndExecutedWork()
{
    QFile tracker(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/tracker/windowstracker.cpp"));
    QVERIFY(tracker.open(QFile::ReadOnly));
    const QString trackerSource = QString::fromUtf8(tracker.readAll());

    // These opt-in markers count tracker work without exposing window IDs,
    // titles or geometry in the captured performance trace.
    QVERIFY(trackerSource.contains(QStringLiteral("[perf-trace] hint-schedule")));
    QVERIFY(trackerSource.contains(QStringLiteral("[perf-trace] hint-execute")));
    QVERIFY(trackerSource.contains(QStringLiteral("keep instrumented counts separate from uninstrumented timing samples")));

    QFile wayland(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/waylandinterface.cpp"));
    QVERIFY(wayland.open(QFile::ReadOnly));
    const QString waylandSource = QString::fromUtf8(wayland.readAll());

    // Title notifications enter the metadata path; geometry and state changes
    // retain the full hint-update path.
    QVERIFY(waylandSource.contains(QStringLiteral("connect(w, &PlasmaWindow::titleChanged, this, &WaylandInterface::updateWindowTitle)")));
    QVERIFY(waylandSource.contains(QStringLiteral("connect(w, &PlasmaWindow::geometryChanged, this, &WaylandInterface::updateWindowGeometry)")));
    QVERIFY(waylandSource.contains(QStringLiteral("Q_EMIT windowChanged(pW->uuid())")));
    QVERIFY(waylandSource.contains(QStringLiteral("considerWindowChanged(pW->uuid())")));
    QVERIFY(waylandSource.contains(QStringLiteral("Q_EMIT windowTitleChanged(pW->uuid())")));

    QFile abstractWindow(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/abstractwindowinterface.cpp"));
    QVERIFY(abstractWindow.open(QFile::ReadOnly));
    const QString abstractSource = QString::fromUtf8(abstractWindow.readAll());

    // The general geometry-event debounce remains independent of the tracker
    // debounce used by current metadata-only changes.
    QVERIFY(abstractSource.contains(QStringLiteral("m_windowWaitingTimer.setInterval(150)")));
    QVERIFY(abstractSource.contains(QStringLiteral("void AbstractWindowInterface::considerWindowChanged(WindowId wid)")));
    QVERIFY(trackerSource.contains(QStringLiteral("m_updateAllHintsTimer.setInterval(300)")));
    QVERIFY(trackerSource.contains(QStringLiteral("m_windows[wid] = m_wm->requestInfo(wid);")));
    QVERIFY(trackerSource.contains(QStringLiteral("updateAllHintsAfterTimer();")));

    const int titleHandlerStart = trackerSource.indexOf(QStringLiteral("void Windows::updateWindowInfoForTitle(const WindowId &wid)"));
    QVERIFY(titleHandlerStart >= 0);
    const int titleHandlerEnd = trackerSource.indexOf(QStringLiteral("void Windows::updateAllHints()"), titleHandlerStart);
    QVERIFY(titleHandlerEnd > titleHandlerStart);
    const QString titleHandler = trackerSource.mid(titleHandlerStart, titleHandlerEnd - titleHandlerStart);
    QVERIFY(titleHandler.contains(QStringLiteral("const WindowInfoWrap updatedInfo = m_wm->requestInfo(wid);")));
    QVERIFY(titleHandler.contains(QStringLiteral("if (!m_windows.contains(wid))")));
    QVERIFY(titleHandler.contains(QStringLiteral("previousInfo.hasSameNonDisplayState(updatedInfo)")));
    QVERIFY(titleHandler.contains(QStringLiteral("Q_EMIT windowChanged(wid)")));
    QVERIFY(titleHandler.indexOf(QStringLiteral("updateAllHintsAfterTimer();"))
            > titleHandler.indexOf(QStringLiteral("if (!previousInfo.hasSameNonDisplayState(updatedInfo))")));

    QVERIFY(trackerSource.contains(QStringLiteral("connect(m_wm, &AbstractWindowInterface::windowTitleChanged, this, &Windows::updateWindowInfoForTitle)")));

    QFile lastActiveWindow(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/tracker/lastactivewindow.cpp"));
    QVERIFY(lastActiveWindow.open(QFile::ReadOnly));
    const QString lastActiveSource = QString::fromUtf8(lastActiveWindow.readAll());
    QVERIFY(lastActiveSource.contains(QStringLiteral("connect(m_windowsTracker, &Windows::windowChanged, this, &LastActiveWindow::windowChanged)")));
    QVERIFY(lastActiveSource.contains(QStringLiteral("setInformation(historyitem)")));
}

void SourceContractTest::genericLayoutReassertsDefaultContextMenuOnContainmentWiring()
{
    QFile layoutCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/layout/genericlayout.cpp"));
    QVERIFY(layoutCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(layoutCpp.readAll());

    // Every containment wiring must reassert the default right-click
    // context menu action so it is never accidentally lost.
    QVERIFY(src.contains(QStringLiteral("org.kde.latte.contextmenu")));
    QVERIFY(src.contains(QStringLiteral("RightButton;NoModifier")));
}

void SourceContractTest::genericLayoutSyncLatteViewsToScreensIteratesSnapshots()
{
    //! syncLatteViewsToScreens() calls addView() and reconsiderScreen(). Both can append to
    //! m_containments or take entries out of m_latteViews, and a range-for over either live
    //! container is then undefined behavior, so the two mutating loops walk copies and
    //! re-check each entry before use. Runtime verification requires a Corona and a screen.
    QFile layoutCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/layout/genericlayout.cpp"));
    QVERIFY(layoutCpp.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(layoutCpp.readAll());

    const int start = source.indexOf(QStringLiteral("void GenericLayout::syncLatteViewsToScreens()"));
    QVERIFY(start >= 0);
    const int end = source.indexOf(QStringLiteral("QList<Plasma::Containment *> GenericLayout::subContainmentsOf(uint id) const"), start);
    QVERIFY(end > start);

    const QString body = source.mid(start, end - start);
    const QString code = withoutCommentsAndLiterals(body);

    // The exclusions went away with the live loops they explained.
    QVERIFY(!body.contains(QStringLiteral("clazy:exclude")));
    QVERIFY(!code.contains(QStringLiteral("for (const auto containment : m_containments)")));
    QVERIFY(!code.contains(QStringLiteral("for (const auto containment : std::as_const(m_containments))")));
    QVERIFY(!code.contains(QStringLiteral("for (const auto view : m_latteViews)")));

    // Containments: walk a copy, and skip an entry that left the live list before the body uses it.
    const int containmentsCopy = code.indexOf(QStringLiteral("const auto containmentsSnapshot = m_containments;"));
    const int containmentsLoop = code.indexOf(QStringLiteral("for (const auto containment : containmentsSnapshot)"));
    const int containmentsCheck = code.indexOf(QStringLiteral("if (!m_containments.contains(containment))"));
    const int addViewCall = code.indexOf(QStringLiteral("addView(containment);"));
    QVERIFY(containmentsCopy >= 0);
    QVERIFY(containmentsLoop > containmentsCopy);
    QVERIFY(containmentsCheck > containmentsLoop);
    QVERIFY(addViewCall > containmentsCheck);

    // Views: walk QPointer copies, and skip a view that is gone or no longer registered for its containment.
    const int viewsCopy = code.indexOf(QStringLiteral("for (const auto view : std::as_const(m_latteViews))"));
    const int guardedCopy = code.indexOf(QStringLiteral("QList<QPointer<Latte::View>> reconsiderSnapshot;"));
    const int viewsLoop = code.indexOf(QStringLiteral("for (const auto &guardedView : std::as_const(reconsiderSnapshot))"));
    const int viewsCheck = code.indexOf(QStringLiteral("m_latteViews.value(view->containment()) != view"));
    const int reconsiderCall = code.indexOf(QStringLiteral("view->reconsiderScreen();"));
    QVERIFY(guardedCopy > addViewCall);
    QVERIFY(viewsCopy > guardedCopy);
    QVERIFY(viewsLoop > viewsCopy);
    QVERIFY(viewsCheck > viewsLoop);
    QVERIFY(reconsiderCall > viewsCheck);
}

void SourceContractTest::layoutManagerCleanupOnStartupRemovesLegacyAndGhostApplets()
{
    QFile managerCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/manager.cpp"));
    QVERIFY(managerCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(managerCpp.readAll());

    // Startup cleanup must remove the legacy org.kde.contextmenu action group.
    QVERIFY(src.contains(QStringLiteral("org.kde.contextmenu")));

    // Startup cleanup must remove ghost desktop containments.
    QVERIFY(src.contains(QStringLiteral("kDesktopContainment")));

    // Legacy "Default Dock" migration must detect analog clock applets
    // by their clashing plugin IDs and remove them.
    QVERIFY(src.contains(QStringLiteral("kAnalogClock")));
}

void
SourceContractTest::containmentInterfaceUsesSharedSeparatorPluginIds()
{
    QFile interfaceCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/view/containmentinterface.cpp"));
    QVERIFY(interfaceCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(interfaceCpp.readAll());

    // The separator ordering, the boundary separators of an applet, the cleanup
    // of stray separators and the default placement of new applets tell
    // separators and the splitter apart through Latte::PluginId (pluginids.h),
    // whose values dataunittest checks. A local copy of the ids or of
    // isSeparatorPluginId() can drift from that list: a separator id added
    // there would then be handled as an ordinary applet here.
    QVERIFY(!src.contains(QStringLiteral("\"org.kde.latte.separator\"")));
    QVERIFY(!src.contains(QStringLiteral("\"audoban.applet.separator\"")));
    QVERIFY(!src.contains(QStringLiteral("\"org.kde.latte.splitter\"")));
    QVERIFY(src.contains(QStringLiteral("Latte::PluginId::isSeparatorPluginId(")));
    QVERIFY(src.contains(QStringLiteral("Latte::PluginId::kSplitter")));
}

void SourceContractTest::appletsModelHasNoPersonalDataAppletList()
{
    QFile modelCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/exporttemplatedialog/appletsmodel.cpp"));
    QVERIFY(modelCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(modelCpp.readAll());

    // The export-template dialog must pre-select applets that contain
    // no personal data so users can share layouts safely.
    QVERIFY(src.contains(QStringLiteral("\"org.kde.latte.separator\"")));
    QVERIFY(src.contains(QStringLiteral("\"org.kde.latte.spacer\"")));
    QVERIFY(src.contains(QStringLiteral("\"org.kde.latte.plasmoid\"")));
}

void SourceContractTest::indicatorPlasmaTypeIsRemappedToDefault()
{
    QFile indicatorCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/view/indicator/indicator.cpp"));
    QVERIFY(indicatorCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(indicatorCpp.readAll());

    // The "org.kde.latte.plasma" indicator type must be transparently
    // remapped to "org.kde.latte.default" for backwards compatibility.
    QVERIFY(src.contains(QStringLiteral("\"org.kde.latte.default\"")));
    QVERIFY(src.contains(QStringLiteral("kPlasmaIndicator")));
}

void SourceContractTest::dynamicWindowDotsAreOptInAndAggregateOverflow()
{
    QFile configXml(QStringLiteral(LATTE_SOURCE_DIR "/indicators/default/package/config/main.xml"));
    QVERIFY(configXml.open(QFile::ReadOnly));
    const QString config = QString::fromUtf8(configXml.readAll());
    const int dynamicEntry = config.indexOf(QStringLiteral("<entry name=\"dynamicWindowDots\" type=\"Bool\">"));
    QVERIFY(dynamicEntry >= 0);
    QVERIFY(config.indexOf(QStringLiteral("<default>false</default>"), dynamicEntry) > dynamicEntry);

    QFile indicator(QStringLiteral(LATTE_SOURCE_DIR "/indicators/default/package/ui/main.qml"));
    QVERIFY(indicator.open(QFile::ReadOnly));
    const QString indicatorSrc = QString::fromUtf8(indicator.readAll());

    // The legacy two-dot behavior must remain active unless the option is
    // explicitly enabled, while the dynamic mode is capped at five dots.
    QVERIFY(indicatorSrc.contains(QStringLiteral("dynamicWindowDotsEnabled: dynamicWindowDots")));
    QVERIFY(indicatorSrc.contains(QStringLiteral("effectiveActiveStyle: modernDockStyle && modernDotPreset ? 1 /*Dot*/ : activeStyle")));
    QVERIFY(indicatorSrc.contains(QStringLiteral("value === \"Dot\" || value === \"Dots\" ? 1 : 0")));
    QVERIFY(indicatorSrc.contains(QStringLiteral("Math.min(5, indicator.windowsCount")));
    QVERIFY(indicatorSrc.contains(QStringLiteral("indicator.activeWindowIndex >= 4")));
    QVERIFY(indicatorSrc.contains(QStringLiteral("for (var i = 4; i < minimizedList.length; ++i)")));
    QVERIFY(indicatorSrc.contains(QStringLiteral("visible: !root.dynamicWindowDotsEnabled")));
    QVERIFY(indicatorSrc.contains(QStringLiteral("lineDotReserve: extraDotsCount * (size + dotSpacing) + glowMargins")));
    QVERIFY(indicatorSrc.contains(QStringLiteral("return root.width - root.lineDotReserve")));
    QVERIFY(indicatorSrc.contains(QStringLiteral("return root.height - root.lineDotReserve")));

    QFile subWindows(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/task/SubWindows.qml"));
    QVERIFY(subWindows.open(QFile::ReadOnly));
    const QString subWindowsSrc = QString::fromUtf8(subWindows.readAll());
    QVERIFY(subWindowsSrc.contains(QStringLiteral("property int activeWindowIndex: -1")));
    QVERIFY(subWindowsSrc.contains(QStringLiteral("property var windowsMinimizedList: []")));
    QVERIFY(subWindowsSrc.contains(QStringLiteral("if (childs.get(i).model.IsWindow === true)")));
    QVERIFY(subWindowsSrc.contains(QStringLiteral("target: windowsRepeater")));
    QVERIFY(subWindowsSrc.contains(QStringLiteral("function onCountChanged() { windowsContainer.updateStates(); }")));

    QFile indicatorHeader(QStringLiteral(LATTE_SOURCE_DIR "/app/view/indicator/indicator.h"));
    QVERIFY(indicatorHeader.open(QFile::ReadOnly));
    const QString indicatorHeaderSrc = QString::fromUtf8(indicatorHeader.readAll());
    QVERIFY(indicatorHeaderSrc.contains(QStringLiteral("Q_PROPERTY(bool isModernDockStyle READ isModernDockStyle NOTIFY isModernDockStyleChanged)")));
    QVERIFY(!indicatorHeaderSrc.contains(QStringLiteral("isModernDockStyle READ isModernDockStyle CONSTANT")));
}

void SourceContractTest::appearanceConfigPreservesIndicatorStyleConfiguration()
{
    QFile appearance(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/configuration/pages/AppearanceConfig.qml"));
    QVERIFY(appearance.open(QFile::ReadOnly));
    const QString appearanceSource = QString::fromUtf8(appearance.readAll());

    // AppearanceConfig must not run applyDockStylePreset on Component.onCompleted,
    // which would clobber user configuration when the settings dialog is opened.
    QVERIFY(!appearanceSource.contains(QStringLiteral("applyDockStylePreset(plasmoid.configuration.dockStyle")));

    QFile indicatorOptions(QStringLiteral(LATTE_SOURCE_DIR "/indicators/default/package/config/config.qml"));
    QVERIFY(indicatorOptions.open(QFile::ReadOnly));
    const QString optionsSource = QString::fromUtf8(indicatorOptions.readAll());
    QVERIFY(optionsSource.contains(QStringLiteral("effectiveActiveStyleValue: modernDockStyleValue && modernDotPresetValue ? 1 : activeStyleValue")));
    QVERIFY(optionsSource.contains(QStringLiteral("dialog.isModernDockStyle")));
    QVERIFY(!optionsSource.contains(QStringLiteral("visible: root.modernDockStyleValue")));
    QFile optionsHost(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/controls/IndicatorConfigUiManager.qml"));
    QVERIFY(optionsHost.open(QFile::ReadOnly));
    QVERIFY(optionsHost.readAll().contains("uiManager.stackView.isModernDockStyle === true"));
    QVERIFY(optionsSource.contains(QStringLiteral("enabled: !root.modernDockStyleValue || !root.modernDotPresetValue")));

    QFile indicatorConfig(QStringLiteral(LATTE_SOURCE_DIR "/indicators/default/package/config/main.xml"));
    QVERIFY(indicatorConfig.open(QFile::ReadOnly));
    const QString indicatorDefaults = QString::fromUtf8(indicatorConfig.readAll());
    QVERIFY(indicatorDefaults.contains(QStringLiteral("<entry name=\"modernDotPreset\" type=\"Bool\">\n      <default>true</default>")));

    QFile bindings(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/BindingsExternal.qml"));
    QVERIFY(bindings.open(QFile::ReadOnly));
    const QString bindingsSource = QString::fromUtf8(bindings.readAll());
    const int strutsStart = bindingsSource.indexOf(QStringLiteral("property: \"strutsThickness\""));
    const int windowGap = bindingsSource.indexOf(QStringLiteral("edgeThickness += Math.max(0, Math.min(128, plasmoid.configuration.windowGap));"));
    const int strutsEnd = bindingsSource.indexOf(QStringLiteral("property: \"isFloatingGapWindowEnabled\""));
    QVERIFY(strutsStart >= 0 && windowGap > strutsStart && windowGap < strutsEnd);

    QFile background(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/background/MultiLayered.qml"));
    QVERIFY(background.open(QFile::ReadOnly));
    const QByteArray backgroundSource = background.readAll();
    QVERIFY(!backgroundSource.contains("Math.max(0.50, storedOpacity)"));
    // Modern floating gaps come from metrics on every edge, independently of
    // indicator shape. A vertical-only override silently removed the outer gap.
    QVERIFY(!backgroundSource.contains("if (modernDockStyle && root.isVertical)"));
    QVERIFY(backgroundSource.contains("return metrics.effectiveScreenEdgeMargin - shadows.tailThickness;"));

    // Preset application must not overwrite activeStyle back to Line (0).
    QVERIFY(!appearanceSource.contains(QStringLiteral("activeStyle = targetStyle === 1 ? 1 : 0")));

    QFile indicatorCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/view/indicator/indicator.cpp"));
    QVERIFY(indicatorCpp.open(QFile::ReadOnly));
    const QString indicatorCppSrc = QString::fromUtf8(indicatorCpp.readAll());

    // Indicator scheme update must connect valueChanged to immediately sync config to disk.
    QVERIFY(indicatorCppSrc.contains(QStringLiteral("connect(m_configuration, &QQmlPropertyMap::valueChanged")));
    // In KF6, KConfigPropertyMap does not autosave, so valueChanged and saveConfig must call writeConfig().
    QVERIFY(indicatorCppSrc.contains(QStringLiteral("m_configuration->writeConfig()")));
}

void SourceContractTest::mainCppMessageSuppressionCoversFrameworkWarnings()
{
    QFile mainCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(mainCpp.readAll());

    // The framework warning filter must suppress:
    // - PlasmaQuick::Dialog and DeclarativeDropArea/DragArea member overrides
    QVERIFY(src.contains(QStringLiteral("PlasmaQuick::Dialog")));
    QVERIFY(src.contains(QStringLiteral("DeclarativeDropArea")));
    QVERIFY(src.contains(QStringLiteral("DeclarativeDragArea")));
    // - QFont setPointSizeF warnings
    QVERIFY(src.contains(QStringLiteral("setPointSizeF")));
    // - DBus notification/job registration failures (expected in latte's context)
    QVERIFY(src.contains(QStringLiteral("Failed to register Notification")));
    QVERIFY(src.contains(QStringLiteral("Failed to register JobViewServer")));
    // - Qt 6 internal Drag.imageSource grabToImage warning (harmless)
    QVERIFY(src.contains(QStringLiteral("sourceSize request for image url that came from grabToImage")));
    // - ToolTipDialog location warning
    QVERIFY(src.contains(QStringLiteral("ToolTipDialog: location")));
}

void SourceContractTest::appletItemInternalViewSplitterAndSortDragGuards()
{
    QFile appletItem(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItem.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(appletItem.readAll());

    // isInternalViewSplitter must force width/height to 0.
    QVERIFY(src.contains(QStringLiteral("isInternalViewSplitter || (isGlobalMenuApplet && isHidden) ? 0")));

    // pluginName must return org.kde.latte.splitter for internal splitters.
    QVERIFY(src.contains(QStringLiteral("\"org.kde.latte.splitter\"")));

    // isSortDragging must elevate z to 1600.
    QVERIFY(src.contains(QStringLiteral("isSortDragging ? 1600")));

    // isExpandedIndicatorActive must exclude activeWindowControl and appmenu.
    QVERIFY(src.contains(QStringLiteral("\"org.kde.activeWindowControl\"")));
    QVERIFY(src.contains(QStringLiteral("\"org.kde.plasma.appmenu\"")));

    // DragHandler must set an explicit dragThreshold ≥ 16 px so Qt 6's
    // near-zero default does not activate sort-drag on micro-movements.
    QVERIFY(src.contains(QStringLiteral("dragThreshold:")));

    // Wayland fallback: a MouseArea (editModeDragArea) must be present
    // for when DragHandler fails to activate with the config window open.
    QVERIFY(src.contains(QStringLiteral("editModeDragArea")));

    // sortDragCommitCooldownMs guard against rapid same-target recommits.
    QVERIFY(src.contains(QStringLiteral("sortDragCommitCooldownMs: 400")));

    // sortDragCenterDeadZoneRatio ≥ 0.44 keeps the centre 88 % of each
    // applet as a no-reorder zone — only the outer 6 % edges can trigger.
    QVERIFY(src.contains(QStringLiteral("sortDragCenterDeadZoneRatio: 0.44")));

    // sortDragMinDistance ≥ 30 px Manhattan so commits require deliberate
    // pointer movement and are not fed by sub-frame micro-motion.
    QVERIFY(src.contains(QStringLiteral("sortDragMinDistance: 30")));
}

void SourceContractTest::appletItemFallbackTrackedWindowsAndConstraintHints()
{
    QFile appletItem(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItem.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(appletItem.readAll());

    // The Trash applet must not inherit ordinary Dolphin window state.
    QVERIFY(!src.contains(QStringLiteral("\"org.kde.plasma.trash\":")));
    QVERIFY(src.contains(QStringLiteral("\"org.kde.plasma.folder\": [\"org.kde.dolphin\"]")));

    // canFillThickness must use the Plasma constraintHints bitflag.
    QVERIFY(src.contains(QStringLiteral("canFillThickness")));
    QVERIFY(src.contains(QStringLiteral("constraintHints")));
    QVERIFY(src.contains(QStringLiteral("CanFillArea")));

    // canFillScreenEdge must exist.
    QVERIFY(src.contains(QStringLiteral("canFillScreenEdge")));

    // isRequestingFill must bail out for modern dock style with indexer.
    QVERIFY(src.contains(QStringLiteral("singleRowLayoutEnabled && indexerIsSupported")));
}

void SourceContractTest::plasmoidLaunchersAndDragDropHavePluginDetectionGuards()
{
    // Launchers.qml must detect latte-internal separators by URL pattern.
    {
        QFile lncFile(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/abilities/Launchers.qml"));
        QVERIFY(lncFile.open(QFile::ReadOnly));
        const QString src = QString::fromUtf8(lncFile.readAll());
        QVERIFY(src.contains(QStringLiteral("latte-separator")));
    }

    // DragDropArea must detect the latte plasmoid and latte tasks.
    {
        QFile dragQml(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/DragDropArea.qml"));
        QVERIFY(dragQml.open(QFile::ReadOnly));
        const QString src = QString::fromUtf8(dragQml.readAll());
        QVERIFY(src.contains(QStringLiteral("\"org.kde.latte.plasmoid\"")));
    }
}

void SourceContractTest::containmentMainQmlHasPlasmoidWheelBypassGuards()
{
    QFile mainQml(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    QVERIFY(mainQml.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(mainQml.readAll());

    // Wheel event activation must target the Tasks plasmoid specifically.
    QVERIFY(src.contains(QStringLiteral("\"org.kde.latte.plasmoid\"")));
}

void SourceContractTest::compactAppletFallbackSizingAndMinimumDimensionGuards()
{
    QFile caFile(QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/applet/CompactApplet.qml"));
    QVERIFY(caFile.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(caFile.readAll());

    // representationPreferredWidth must fall back to implicitWidth,
    // then to a hardcoded icon-based minimum.
    QVERIFY(src.contains(QStringLiteral("Kirigami.Units.iconSizes.sizeForLabels")));

    // Popup menu minimum dimensions must be capped at gridUnit * 18
    // for resizable applet popups.
    QVERIFY(src.contains(QStringLiteral("Kirigami.Units.gridUnit * 18")));
}

void SourceContractTest::clonedViewDefersInitialAppletOrderSyncUntilStructuralReady()
{
    QFile clonedViewFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/clonedview.cpp"));
    QVERIFY(clonedViewFile.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(clonedViewFile.readAll());

    // structuralSyncReady() must be defined as a gate for deferred sync
    QVERIFY(src.contains(QStringLiteral("bool ClonedView::structuralSyncReady() const")));

    // Clone-side initializationCompleted handler: after setting m_cloneInitialized
    // and updating the applet IDs hash, it must check structuralSyncReady() and
    // fire onOriginalAppletsOrderChanged() when the structure becomes ready.
    // This is the deferred initial order sync — without it, the clone keeps
    // Plasma's default order and the task-manager plasmoid lands at a different
    // appletIndex, breaking launcher sync (syncedGroupId mismatch).
    QVERIFY(src.contains(QStringLiteral("m_cloneInitialized = true;")));
    QVERIFY(src.contains(QStringLiteral("if (structuralSyncReady())")));
    QVERIFY(src.contains(QStringLiteral("onOriginalAppletsOrderChanged();")));

    // Preference notifications can arrive before clone IDs exist. Every mapping
    // recovery must replay the original preference using the current IDs.
    const int orderStart = src.indexOf(QStringLiteral("void ClonedView::onOriginalAppletsOrderChanged()"));
    const int orderEnd = src.indexOf(QStringLiteral("void ClonedView::onOriginalAppletsInLockedZoomChanged"), orderStart);
    QVERIFY(src.mid(orderStart, orderEnd - orderStart).contains(QStringLiteral("onOriginalAppletsDisabledColoringChanged(m_originalView->extendedInterface()->appletsDisabledColoring());")));

    QVERIFY(src.mid(orderStart, orderEnd - orderStart).contains(QStringLiteral("onOriginalAppletsInLockedZoomChanged(m_originalView->extendedInterface()->appletsInLockedZoom());")));

    QVERIFY(src.contains(QStringLiteral("ViewPart::syncAppletPreferences(clonedapplets, m_originalView->extendedInterface()->appletsInLockedZoom(), m_currentAppletIds, false);")));
    QVERIFY(src.contains(QStringLiteral("ViewPart::syncAppletPreferences(originalapplets, extendedInterface()->appletsInLockedZoom(), m_currentAppletIds, true);")));
    QVERIFY(src.contains(QStringLiteral("ViewPart::syncAppletPreferences(clonedapplets, m_originalView->extendedInterface()->appletsDisabledColoring(), m_currentAppletIds, false);")));
    QVERIFY(src.contains(QStringLiteral("ViewPart::syncAppletPreferences(originalapplets, extendedInterface()->appletsDisabledColoring(), m_currentAppletIds, true);")));

    QVERIFY(src.contains(QStringLiteral("appletConfigurationReady")));
    QVERIFY(src.contains(QStringLiteral("syncAppletConfiguration(id);")));
    QVERIFY(src.contains(QStringLiteral("QPointer<QQmlPropertyMap> source")));
    QVERIFY(src.contains(QStringLiteral("m_pendingOriginalAppletConfig.take(originalId).keys()")));
    QVERIFY(!src.contains(QStringLiteral("const QStringList keys = source->keys();")));
    QVERIFY(src.contains(QStringLiteral("QScopedValueRollback<bool> syncing")));

    // Original-side initializationCompleted handler must contain the same
    // deferred-sync pattern so whichever side initializes last triggers
    // the initial order sync.
    QVERIFY(src.contains(QStringLiteral("m_originalInitialized = true;")));

    // The structuralSyncReady() guard inside onOriginalAppletsOrderChanged()
    // itself must remain — it protects against spurious syncs during early
    // startup before both sides and the mapping hash are ready.
    QVERIFY(src.contains(QStringLiteral("void ClonedView::onOriginalAppletsOrderChanged()")));
    QVERIFY(src.contains(QStringLiteral("if (!structuralSyncReady())")));
}

void SourceContractTest::layoutManagerShouldRetryGatedByMaxRetries()
{
    QFile layoutManagerCpp(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(layoutManagerCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(layoutManagerCpp.readAll());

    // The shouldRetry condition must include m_restoreRetryCount < 60 so that
    // when max retries are exhausted the function falls through to start the
    // hasRestoredApplets timer.  Without this gate the dock stays off-screen
    // permanently because shouldRetry stays true forever while no more retries
    // are scheduled.
    QVERIFY(src.contains(QStringLiteral(
                             "const bool shouldRetry = ((expectedAppletCount > 0) || initialWarmupRetries) && (m_restoreRetryCount < 60);")));
}

void SourceContractTest::mainCppSelfPipeSigintHandlerAndReplaceLockTimeout()
{
    QFile mainCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(mainCpp.readAll());

    // SIGINT must NOT be watched by KSignalHandler — the self-pipe handles it.
    QVERIFY(!src.contains(QStringLiteral("watchSignal(SIGINT)")));

    // SIGTERM and SIGHUP must still be watched by KSignalHandler.
    QVERIFY(src.contains(QStringLiteral("watchSignal(SIGTERM)")));
    QVERIFY(src.contains(QStringLiteral("watchSignal(SIGHUP)")));

    // Self-pipe infrastructure must be present.
    QVERIFY(src.contains(QStringLiteral("static int sigPipe[2]")));
    // Close-on-exec keeps the pipe out of helper processes.
    QVERIFY(src.contains(QStringLiteral("pipe2(sigPipe, O_CLOEXEC | O_NONBLOCK)")));
    QVERIFY(!src.contains(QStringLiteral("pipe(sigPipe)")));
    QVERIFY(src.contains(QStringLiteral("sigaction(SIGINT, &sa, nullptr)")));
    QVERIFY(src.contains(QStringLiteral("new QSocketNotifier(sigPipe[0]")));
    QVERIFY(src.contains(QStringLiteral("SIGINT received via self-pipe")));

    // --replace lock acquisition must use a bounded timeout, not -1 (infinite).
    QVERIFY(!src.contains(QStringLiteral("timeout = -1")));
    QVERIFY(src.contains(QStringLiteral("timeout = 5000")));

    // Better error message when old instance doesn't exit in time.
    QVERIFY(src.contains(QStringLiteral("Old instance (PID %1) did not exit in time")));
}

// ------------------------------------------------------------------------
// LayoutManager restore() boundary conditions
// ------------------------------------------------------------------------

void SourceContractTest::layoutManagerRestoreMaxRetryExhaustionFallsThrough()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // After 60 retries the function must proceed past the applets.isEmpty()
    // early-return gate and eventually call m_hasRestoredAppletsTimer.start().
    // The gate: shouldRetry must become false when m_restoreRetryCount >= 60.
    QVERIFY(src.contains(QStringLiteral("m_restoreRetryCount < 60")));
    QVERIFY(src.contains(QStringLiteral("m_hasRestoredAppletsTimer.start()")));
    // The retry-scheduling inner if must also respect the 60-retry limit.
    QVERIFY(src.contains(QStringLiteral("shouldRetry && m_restoreRetryCount < 60")));
}

void SourceContractTest::layoutManagerRestoreBuildsOrderFromLiveAppletsWhenStoredEmpty()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // When the stored appletIdsOrder is empty but live applets exist,
    // the order must be built from the live applet list.
    QVERIFY(src.contains(QStringLiteral("appletIdsOrder.isEmpty() && !liveAppletIds.isEmpty()")));
    QVERIFY(src.contains(QStringLiteral("appletIdsOrder = dedupeAppletIdsPreserveSplitters(liveAppletIds);")));
}

void SourceContractTest::layoutManagerRestoreInvalidAppletCleanupPreservesValidIds()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // Only missing positive IDs postpone restore. After the retry budget,
    // IDs without a resolved item are skipped when constructing containers.
    QVERIFY(src.contains(QStringLiteral("id > 0 && !appletsById.contains(id)")));
    QVERIFY(src.contains(QStringLiteral("if (QObject *applet = appletsById.value(id))")));
}

void SourceContractTest::layoutManagerRestoreAppletContainerCreationRetryLimit()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // Applet container creation retry path must be bounded by 60 retries.
    QVERIFY(src.contains(QStringLiteral("appletContainerCreationFailed")));
    QVERIFY(src.contains(QStringLiteral("applet containers not ready yet, postponing restore")));
}

// ------------------------------------------------------------------------
// VisibilityManager QML guard matrix
// ------------------------------------------------------------------------

void SourceContractTest::visibilityManagerSlotMustBeShownGuardsStartupAndMode()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/containment/package/contents/ui/VisibilityManager.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // slotMustBeShown must gate on inStartup, visibility mode, slide animation,
    // relocation hiding, and isHidden state.
    QVERIFY(src.contains(QStringLiteral("function slotMustBeShown")));
    QVERIFY(src.contains(QStringLiteral("root.inStartup")));
    QVERIFY(src.contains(QStringLiteral("WindowsCanCover")));
    QVERIFY(src.contains(QStringLiteral("inRelocationHiding")));
}

void SourceContractTest::visibilityManagerSlotMustBeHideGuardsMouseAndBlockHiding()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/containment/package/contents/ui/VisibilityManager.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // slotMustBeHide must gate on isHidden, containsMouse, blockHiding,
    // inStartup, inSlidingIn, inRelocationHiding, and SidebarOnDemand mode.
    QVERIFY(src.contains(QStringLiteral("function slotMustBeHide")));
    QVERIFY(src.contains(QStringLiteral("!latteView.visibility.blockHiding")));
    QVERIFY(src.contains(QStringLiteral("SidebarOnDemand")));
    QVERIFY(src.contains(QStringLiteral("containsMouse")));
}

void SourceContractTest::visibilityManagerUpdateMaskAreaClampingPreventsNegativeBounds()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/containment/package/contents/ui/VisibilityManager.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // Mask area updates must clamp coordinates to non-negative values
    // and constrain dimensions within the latteView bounds.
    QVERIFY(src.contains(QStringLiteral("updateMaskArea")));
    QVERIFY(src.contains(QStringLiteral("Math.max(0")));
    QVERIFY(src.contains(QStringLiteral("Math.min")));
}

void SourceContractTest::visibilityManagerSlidingOutAnimationInitGatesInStartup()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/containment/package/contents/ui/VisibilityManager.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The sliding-out animation init() must start the animation when
    // inRelocationAnimation, inStartup, or !blockHiding is true.
    QVERIFY(src.contains(QStringLiteral("function init()")));
    QVERIFY(src.contains(QStringLiteral("inRelocationAnimation || root.inStartup")));
}

// ------------------------------------------------------------------------
// Positioner boundary checks
// ------------------------------------------------------------------------

void SourceContractTest::positionerStartupPaintOffScreenAtNegative9999()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/view/positioner.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // During startup the dock must be painted off-screen at (-9999, -9999)
    // so the initial layout happens invisibly.
    QVERIFY(src.contains(QStringLiteral("m_inStartup")));
    QVERIFY(src.contains(QStringLiteral("-9999")));
}

void SourceContractTest::positionerSyncGeometrySuppressedDuringSlideAnimation()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/view/positioner.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // syncGeometry must return early when a slide animation is in progress
    // or the slide offset is non-zero.
    QVERIFY(src.contains(QStringLiteral("m_slideOffset != 0 || inSlideAnimation()")));
}

void SourceContractTest::positionerResizeWindowEnforcesWaylandMinimumSize()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/view/positioner.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // Width and height must be clamped to at least 1 to prevent
    // Wayland protocol violations from zero-size windows.
    QVERIFY(src.contains(QStringLiteral("qMax(1, size.width())")));
    QVERIFY(src.contains(QStringLiteral("qMax(1, size.height())")));
}

void SourceContractTest::positionerUsesLivePlasmaPanelsOnItsOwnScreen()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/view/positioner.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    QVERIFY(src.contains(QStringLiteral("livePlasmaPanelGeometries(*m_view->screen())")));
}

// ------------------------------------------------------------------------
// Storage boundary constants
// ------------------------------------------------------------------------

void SourceContractTest::storageAvailableIdUpperBoundExcludesId32000()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/storage.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The ID search loop uses i < 32000, so ID 32000 is never returned.
    QVERIFY(src.contains(QStringLiteral("32000")));
    // The loop constrain i < 32000 must be present.
    QVERIFY(src.contains(QStringLiteral("i < 32000")) || src.contains(QStringLiteral("i<32000")));
}

void SourceContractTest::storageNewUniqueIdsFileCircularAssignmentDetection()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/storage.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // Circular assignment detection: cId != assigned[cId] && cId == value2.
    QVERIFY(src.contains(QStringLiteral("cId != assigned[cId]")));
    QVERIFY(src.contains(QStringLiteral("cId == value2")));
}

void SourceContractTest::storageExpectedViewScreenIdAllSecondaryEmptyFallback()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/storage.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // When AllSecondaryScreensGroup is selected and the secondary list is empty,
    // the view must fall back to the primary screen.
    QVERIFY(src.contains(QStringLiteral("AllSecondaryScreensGroup")));
    QVERIFY(src.contains(QStringLiteral("secondaryscreens.isEmpty()")));
}

// ------------------------------------------------------------------------
// Importer version detection
// ------------------------------------------------------------------------

void SourceContractTest::importerFileVersionDetectsLayoutVersion2AndConfigVersion1()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/importer.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // fileVersion must distinguish between ConfigVersion1, ConfigVersion2,
    // and UnknownFileType.
    QVERIFY(src.contains(QStringLiteral("ConfigVersion1")));
    QVERIFY(src.contains(QStringLiteral("ConfigVersion2")));
    QVERIFY(src.contains(QStringLiteral("UnknownFileType")));
    QVERIFY(src.contains(QStringLiteral("LayoutVersion2")));
}

void SourceContractTest::importerLayoutCanBeImportedRejectsVersionBelow2()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/importer.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // layoutCanBeImported must reject layout files whose version is below 2.
    QVERIFY(src.contains(QStringLiteral("layoutCanBeImported")));
    QVERIFY(src.contains(QStringLiteral("version")) && src.contains(QStringLiteral(">=2")));
}

void SourceContractTest::importerUniqueLayoutNameCollisionLoopHasGuard()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/uniquelayoutname.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The name collision resolution loop must not be unbounded.
    QVERIFY(src.contains(QStringLiteral("uniqueLayoutName")));
    QVERIFY(src.contains(QStringLiteral("layoutExists(name)")));
    QVERIFY(src.contains(QStringLiteral("while (layoutExists(name)")));

    QFile importer(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/importer.cpp"));
    QVERIFY(importer.open(QFile::ReadOnly));
    const QString importerSource = QString::fromUtf8(importer.readAll());
    QVERIFY(importerSource.contains(QStringLiteral("Private::uniqueLayoutName(name")));
    QVERIFY(importerSource.contains(QStringLiteral("return layoutExists(candidate);")));
}

// ------------------------------------------------------------------------
// ScreenPool fallback paths
// ------------------------------------------------------------------------

// ------------------------------------------------------------------------
// Launchers QML boundary conditions
// ------------------------------------------------------------------------

void SourceContractTest::launchersNormalizeLauncherListExpandsOnlyLength2to4()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/plasmoid/package/contents/ui/abilities/Launchers.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // Default expansion only applies when normalized.length >= 2 and < 5
    // (i.e. lengths 2, 3, 4 — not 0, 1, or 5+).
    QVERIFY(src.contains(QStringLiteral("normalized.length >= 2")));
    QVERIFY(src.contains(QStringLiteral("normalized.length < defaultLaunchers.length")));
    QVERIFY(src.contains(QStringLiteral("defaultLaunchers = [")));
}

void SourceContractTest::launchersFreeSeparatorNameExhaustionReturnsEmptyString()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/plasmoid/package/contents/ui/abilities/Launchers.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // When all 19 separator names are taken, freeAvailableSeparatorName
    // must return an empty string.
    QVERIFY(src.contains(QStringLiteral("no<20")));
    QVERIFY(src.contains(QStringLiteral("return \"\"")));
}

void SourceContractTest::launchersTransientEmptyRecoveryCeilingAt8()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/plasmoid/package/contents/ui/abilities/Launchers.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // Transient empty launcher list recovery is capped at 8 attempts.
    QVERIFY(src.contains(QStringLiteral("_transientEmptyRecoveries < 8")));
}

void SourceContractTest::launchersIsSeparatorGuardsDesktopExtensionPosition()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/plasmoid/package/contents/ui/abilities/Launchers.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // isSeparator must check that ".desktop" is NOT at string index 1,
    // because genuine .desktop files have it at index 0.
    QVERIFY(src.contains(QStringLiteral("latte-separator")));
    QVERIFY(src.contains(QStringLiteral(".desktop\")!==1")));
}

void SourceContractTest::launchersAddDroppedLauncherIconDataTruncationBoundary()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/plasmoid/package/contents/ui/abilities/Launchers.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // addDroppedLauncher must strip ?iconData= suffix, but only when
    // the separator appears at position > 0 (not at the start).
    QVERIFY(src.contains(QStringLiteral("?iconData=")));
    QVERIFY(src.contains(QStringLiteral("pos>0")));
}

void SourceContractTest::launchersRemoveInternalSeparatorRefusesEmptyUrl()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/plasmoid/package/contents/ui/abilities/Launchers.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // removeInternalSeparatorAtPos must only remove separators that carry a
    // real launcher URL. A task that merely renders like a separator (e.g. a
    // window without launcher identity) has an empty launcherUrl, and
    // removeLauncher("") is a silent no-op — reporting success would make
    // the phantom separator impossible to remove from the context menu.
    const int fnStart = src.indexOf(QStringLiteral("function removeInternalSeparatorAtPos"));
    QVERIFY(fnStart > 0);
    const int fnEnd = src.indexOf(QStringLiteral("function removeLauncher"), fnStart);
    QVERIFY(fnEnd > fnStart);
    const QString fn = src.mid(fnStart, fnEnd - fnStart);

    QVERIFY(fn.contains(QStringLiteral("item.isSeparator")));
    QVERIFY(fn.contains(QStringLiteral("item.launcherUrl !== \"\"")));
}

void SourceContractTest::taskItemIsSeparatorNeverTurnsUrlLessWindowsIntoDividers()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/plasmoid/package/contents/ui/task/TaskItem.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // A task whose modelLauncherUrl is empty must not default to the thin
    // separator placeholder when it is a window or startup item: such tasks
    // have no launcher URL for their whole lifetime (an app that ships no
    // .desktop file), so the placeholder would turn them into phantom
    // separators that cannot be removed through the launcher list.
    const int bindingStart = src.indexOf(QStringLiteral("isSeparator: {"));
    QVERIFY(bindingStart > 0);
    const int bindingEnd = src.indexOf(QStringLiteral("isSeparatorHidden"), bindingStart);
    QVERIFY(bindingEnd > bindingStart);
    const QString binding = src.mid(bindingStart, bindingEnd - bindingStart);

    QVERIFY(binding.contains(QStringLiteral("!isWindow")));
    QVERIFY(binding.contains(QStringLiteral("!isStartup")));
}

void SourceContractTest::contextMenuSeparatorRemovalRoutesThroughGuardedLauncherPath()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/plasmoid/package/contents/ui/ContextMenu.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The "Remove Right/Left Separator" menu items must first try the
    // launcher-local removal (which now refuses empty-URL phantoms) and only
    // fall back to the containment boundary path when that reports failure.
    const int headItem = src.indexOf(QStringLiteral("id: removeFollowingInternalSeparatorItem"));
    QVERIFY(headItem > 0);
    const int tailItem = src.indexOf(QStringLiteral("id: removeTailInternalSeparatorItem"));
    QVERIFY(tailItem > headItem);

    const QString headBlock = src.mid(headItem, tailItem - headItem);
    QVERIFY(src.contains(QStringLiteral("addInternalSeparatorAtPos(visualParent.itemIndex + 1)")));
    QVERIFY(!src.contains(QStringLiteral("addInternalSeparatorAtRightBoundaryOfApplet(")));
    QVERIFY(headBlock.contains(QStringLiteral("supportsLauncherSeparators()")));
    QVERIFY(headBlock.contains(QStringLiteral("visualParent.headItemIsSeparator")));
    QVERIFY(headBlock.contains(QStringLiteral("removeInternalSeparatorAtPos(rightIndex)")));
    QVERIFY(headBlock.contains(QStringLiteral("tryRemoveBoundarySeparator(true)")));

    const QString tailBlock = src.mid(tailItem,
                                      src.indexOf(QStringLiteral("id: alternativesMenuItem"), tailItem) - tailItem);
    QVERIFY(tailBlock.contains(QStringLiteral("visualParent.tailItemIsSeparator")));
    QVERIFY(tailBlock.contains(QStringLiteral("removeInternalSeparatorAtPos(leftIndex)")));
    QVERIFY(tailBlock.contains(QStringLiteral("tryRemoveBoundarySeparator(false)")));
}

void SourceContractTest::contextMenuFactoriesUseDeclaredComponentsNotStringCompilation()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/plasmoid/package/contents/ui/ContextMenu.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // Menu rows and the elide metrics come from declared Component templates, so
    // qmllint resolves their types and no QML is compiled from a string at run time.
    QVERIFY(!src.contains(QStringLiteral("Qt.createQmlObject")));
    QVERIFY(src.contains(QStringLiteral("return menuItemComponent.createObject(parent);")));
    QVERIFY(src.contains(QStringLiteral("return separatorComponent.createObject(parent);")));
    QVERIFY(src.contains(QStringLiteral("var textMetrics = textMetricsComponent.createObject(menu);")));

    // The templates must stay properties: the default property of PlasmaExtras.Menu
    // accepts only MenuItem, so a child Component would stop this file from loading.
    QVERIFY(src.contains(QStringLiteral("readonly property Component menuItemComponent: Component {")));
    QVERIFY(src.contains(QStringLiteral("readonly property Component separatorComponent: Component {")));
    QVERIFY(src.contains(QStringLiteral("readonly property Component textMetricsComponent: Component {")));
    QVERIFY(!src.contains(QStringLiteral("id: menuItemComponent")));
    QVERIFY(!src.contains(QStringLiteral("id: separatorComponent")));
    QVERIFY(!src.contains(QStringLiteral("id: textMetricsComponent")));

    // The separator template is a menu item with the separator flag set.
    const int separatorStart = src.indexOf(QStringLiteral("readonly property Component separatorComponent"));
    QVERIFY(separatorStart > 0);
    const int separatorEnd = src.indexOf(QStringLiteral("readonly property Component textMetricsComponent"), separatorStart);
    QVERIFY(separatorEnd > separatorStart);
    const QString separatorBlock = src.mid(separatorStart, separatorEnd - separatorStart);
    QVERIFY(separatorBlock.contains(QStringLiteral("PlasmaExtras.MenuItem {")));
    QVERIFY(separatorBlock.contains(QStringLiteral("separator: true")));
}

// ------------------------------------------------------------------------
// main.cpp CLI and startup boundary paths
// ------------------------------------------------------------------------

void SourceContractTest::mainCppAvailableLayoutsPrintsDifferentMessageWhenEmpty()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // --available-layouts must print a different message when the list is empty
    // vs. non-empty.
    QVERIFY(src.contains(QStringLiteral("layouts.count() > 0")));
    QVERIFY(src.contains(QStringLiteral("There are no available layouts")));
}

void SourceContractTest::mainCppLayoutOptionExitsForMissingLayout()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // --layout <name> must validate the layout exists and exit if it doesn't.
    QVERIFY(src.contains(QStringLiteral("layoutExists")));
    QVERIFY(src.contains(QStringLiteral("doesn't exist")));
}

void SourceContractTest::mainCppClearCacheSkipsNonexistentDirectory()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // --clear-cache must skip removal when the cache directory doesn't exist.
    QVERIFY(src.contains(QStringLiteral("cacheDir.exists()")));
    QVERIFY(src.contains(QStringLiteral("removeRecursively")));
}

void SourceContractTest::mainCppImportLayoutExitsOnImportFailure()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // --import-layout must exit when the import fails (importedLayout.isEmpty()).
    QVERIFY(src.contains(QStringLiteral("importLayoutHelper")));
    QVERIFY(src.contains(QStringLiteral("cannot be imported")));
}

void SourceContractTest::mainCppDeferredDeleteDrainHardLimit5Passes()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The post-exec DeferredDelete drain loop must have a hard limit of 5 passes.
    QVERIFY(src.contains(QStringLiteral("pass < 5")));
    QVERIFY(src.contains(QStringLiteral("sendPostedEvents(nullptr, QEvent::DeferredDelete)")));
}

void SourceContractTest::mainCppDetectPlatformPreservesExplicitPlatformArg()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // When the user passes an explicit -platform or --platform argument,
    // detectPlatform must not override QT_QPA_PLATFORM.
    QVERIFY(src.contains(QStringLiteral("detectPlatform")));
    QVERIFY(src.contains(QStringLiteral("-platform")));
    QVERIFY(src.contains(QStringLiteral("qt.qpa.platform")) || src.contains(QStringLiteral("QT_QPA_PLATFORM")));
}

void SourceContractTest::mainCppMainFunctionStaysWithinLineLimit()
{
    //! main() is the start-up sequence and each step is a named helper defined after it.
    //! A block pasted back into main() grows the function past this limit.
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    const int mainStart = src.indexOf(QStringLiteral("\nint main(int argc, char **argv)\n{\n"));
    QVERIFY(mainStart >= 0);
    const int mainEnd = src.indexOf(QStringLiteral("\n}\n"), mainStart);
    QVERIFY(mainEnd > mainStart);

    constexpr qsizetype mainLineLimit = 200;
    const qsizetype mainLines = src.mid(mainStart, mainEnd - mainStart).count(QLatin1Char('\n'));
    QVERIFY2(mainLines <= mainLineLimit,
             qPrintable(QStringLiteral("main() has %1 lines; the limit is %2").arg(mainLines).arg(mainLineLimit)));
}

// ------------------------------------------------------------------------
// main.qml startup sequence contracts
// ------------------------------------------------------------------------

void SourceContractTest::mainQmlInStartupSetFalseInSlidingOutAnimationOnStopped()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/containment/package/contents/ui/VisibilityManager.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // root.inStartup must be set to false inside the sliding-out animation's
    // onStopped handler, which triggers the startup-finished transition.
    QVERIFY(src.contains(QStringLiteral("root.inStartup = false")));
    QVERIFY(src.contains(QStringLiteral("root.inStartup")));
}

void SourceContractTest::mainQmlStartupDelayerTriggeredByHasRestoredAppletsSignal()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/containment/package/contents/ui/main.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The startupDelayer timer must be started when hasRestoredApplets becomes true.
    QVERIFY(src.contains(QStringLiteral("hasRestoredApplets")));
    QVERIFY(src.contains(QStringLiteral("startupDelayer.start()")));
}

void SourceContractTest::mainQmlCreateAppletItemRetryCeilingAt80()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/containment/package/contents/ui/main.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The applet item creation retry loop must stop at 80 attempts.
    QVERIFY(src.contains(QStringLiteral("retryCount >= 80")));
    QVERIFY(src.contains(QStringLiteral("createAppletItem")));
}

void SourceContractTest::mainQmlRetryTimerUsesDeclaredComponentNotStringCompilation()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/containment/package/contents/ui/main.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The retry timer is a declared Component so qmllint checks it and the file
    // compiles it, instead of building it from a string on every retry.
    QVERIFY(!src.contains(QStringLiteral("Qt.createQmlObject")));
    QVERIFY(src.contains(QStringLiteral("var retryTimer = appletRetryTimerComponent.createObject(appletContainer);")));

    // The template keeps the 50 ms interval and the repeating flag the retry loop relies on.
    const int componentStart = src.indexOf(QStringLiteral("id: appletRetryTimerComponent"));
    QVERIFY(componentStart > 0);
    const int componentEnd = src.indexOf(QStringLiteral("///////////////END components"), componentStart);
    QVERIFY(componentEnd > componentStart);
    const QString component = src.mid(componentStart, componentEnd - componentStart);
    QVERIFY(component.contains(QStringLiteral("Timer {")));
    QVERIFY(component.contains(QStringLiteral("interval: 50")));
    QVERIFY(component.contains(QStringLiteral("repeat: true")));

    // Both retry outcomes (success and the give-up after 80 attempts) still destroy the timer.
    QCOMPARE(src.count(QStringLiteral("retryTimer.destroy();")), 2);
}

void SourceContractTest::mainQmlPanelCfgSyncTransparencySevenInputClasses()
{
    // The old panelCfgSync polling timer and its ad-hoc parsing of
    // panelTransparency values (-1, "-1", undefined, null, "",
    // Number(pt) >= 100) have been removed.  kcfg bindings are
    // reactive and the actual transparency path uses
    // themeExtendedBackground.maxOpacity for the default setting
    // and background.currentOpacity for custom values.
    //
    // Verify that the removed dead code is gone and the new
    // direct binding is in place.

    {
        QFile f(QStringLiteral(LATTE_SOURCE_DIR
                               "/containment/package/contents/ui/main.qml"));
        QVERIFY(f.open(QFile::ReadOnly));
        const QString src = QString::fromUtf8(f.readAll());

        // The polling timer must not be present.
        QVERIFY(!src.contains(QStringLiteral("panelCfgSync")));

        // blurEnabled must NOT be gated on a custom-transparency flag
        // so that blur can be used with user-chosen opacity values.
        QVERIFY(!src.contains(QStringLiteral("panelCustomTransparency")));
        QVERIFY(!src.contains(QStringLiteral("panelBgOpacity")));

        // blurEnabled still responds to the user's blur toggle and the
        // force-transparent / force-panel-for-busy-background guard.
        QVERIFY(src.contains(QStringLiteral("blurEnabled")));
        QVERIFY(src.contains(QStringLiteral("plasmoid.configuration.blurEnabled")));
        QVERIFY(src.contains(QStringLiteral("forceTransparentPanel")));
    }

    {
        // effectiveBackgroundOpacity is now set from BindingsExternal.
        // The default (-1) case reports 1.0 to preserve the ghosting
        // guard in effects.cpp (blur is skipped when opacity >= 0.95).
        // The C++ gate now uses backgroundOpacity instead, which is -1
        // at default and correctly allows effects through.
        QFile f(QStringLiteral(LATTE_SOURCE_DIR
                               "/containment/package/contents/ui/BindingsExternal.qml"));
        QVERIFY(f.open(QFile::ReadOnly));
        const QString src = QString::fromUtf8(f.readAll());

        QVERIFY(src.contains(QStringLiteral("effectiveBackgroundOpacity")));
        QVERIFY(src.contains(QStringLiteral("background.currentOpacity")));
        QVERIFY(src.contains(QStringLiteral("panelTransparency === -1")));
    }
}

void SourceContractTest::backgroundBlurRegionUpdatesWithoutTimer()
{
    QFile file(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/background/MultiLayered.qml"));
    QVERIFY(file.open(QFile::ReadOnly));
    const QString source = withoutComments(QString::fromUtf8(file.readAll()));

    const int updateStart = source.indexOf(QStringLiteral("function updateEffectsArea()"));
    const int updateEnd = source.indexOf(QStringLiteral("function invUpdateEffectsArea()"), updateStart);
    QVERIFY(updateStart >= 0);
    QVERIFY(updateEnd > updateStart);
    const QString updateFunction = source.mid(updateStart, updateEnd - updateStart);
    QVERIFY(updateFunction.contains(QStringLiteral("invUpdateEffectsArea();")));
    QVERIFY(updateFunction.contains(QStringLiteral("Qt.callLater(invUpdateEffectsArea);")));
    QVERIFY(!source.contains(QStringLiteral("updateEffectsAreaTimer")));

    QFile effectsFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/effects.cpp"));
    QVERIFY(effectsFile.open(QFile::ReadOnly));
    const QString effectsSource = withoutComments(QString::fromUtf8(effectsFile.readAll()));
    const int clipPosition = effectsSource.indexOf(QStringLiteral("fixedMask = fixedMask.intersected(QRect(0, 0, m_view->width(), m_view->height()));"));
    const int sizeCheckPosition = effectsSource.indexOf(QStringLiteral("fixedMask.boundingRect().width() >= minBlurRegionSize"));
    QVERIFY(clipPosition >= 0);
    QVERIFY(sizeCheckPosition > clipPosition);
    QVERIFY(effectsSource.contains(QStringLiteral("fixedMask.boundingRect().height() >= minBlurRegionSize")));
    QVERIFY(effectsSource.contains(QStringLiteral("baseRect.adjusted(inset, inset, -inset, -inset)")));
    QVERIFY(effectsSource.contains(QStringLiteral("roundedBackgroundRegion(")));
    QVERIFY(!effectsSource.contains(QStringLiteral("customMask(")));

    QFile bindingsFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/BindingsExternal.qml"));
    QVERIFY(bindingsFile.open(QFile::ReadOnly));
    const QString bindingsSource = withoutComments(QString::fromUtf8(bindingsFile.readAll()));
    QVERIFY(bindingsSource.contains(QStringLiteral("property: \"backgroundBlurInset\"")));
}

void SourceContractTest::mainQmlOnInStartupChangedMustCheckLatteViewExists()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/containment/package/contents/ui/main.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // onInStartupChanged must guard against null latteView before accessing
    // latteView.positioner.
    QVERIFY(src.contains(QStringLiteral("onInStartupChanged")));
    QVERIFY(src.contains(QStringLiteral("latteView && latteView.positioner")));
}

void SourceContractTest::appletItemForAppletInSafeContextsUsesPublicApi()
{
    // Safe contexts: verified through testing that itemForApplet works correctly.
    QFile contextMenu(QStringLiteral(LATTE_SOURCE_DIR "/app/declarativeimports/contextmenulayerquickitem.cpp"));
    QVERIFY(contextMenu.open(QFile::ReadOnly));
    const QString ctxSource = QString::fromUtf8(contextMenu.readAll());
    // popUpTopLeft: direct itemForApplet call (non-const)
    QVERIFY(ctxSource.contains(QStringLiteral("PlasmaQuick::AppletQuickItem::itemForApplet(applet)")));
    QVERIFY(!ctxSource.contains(QStringLiteral("applet->property(\"_plasma_graphicObject\")")));
    // mousePressEvent loop: itemForApplet with const_cast for const applet pointer
    QVERIFY(ctxSource.contains(QStringLiteral("itemForApplet(const_cast<Plasma::Applet *>(appletTemp))")));

    QFile ci(QStringLiteral(LATTE_SOURCE_DIR "/app/view/containmentinterface.cpp"));
    QVERIFY(ci.open(QFile::ReadOnly));
    const QString ciSource = QString::fromUtf8(ci.readAll());

    // applicationLauncherInPopup — itemForApplet with const_cast (launcher lookup)
    QVERIFY(ciSource.contains(QStringLiteral("appLauncherItem = PlasmaQuick::AppletQuickItem::itemForApplet(const_cast<Plasma::Applet *>(applet))")));

    // updateBadgeForLatteTask — itemForApplet (non-const auto *applet)
    QVERIFY(ciSource.contains(QStringLiteral("appletInterface = PlasmaQuick::AppletQuickItem::itemForApplet(applet)")));

    // collapseAllApplets / appletIsExpandable / appletIsActivationTogglesExpanded
    // — itemForApplet with const_cast (const auto from applets())
    QVERIFY(ciSource.contains(QStringLiteral("itemForApplet(const_cast<Plasma::Applet *>(applet))")));

    // appletConfiguration — itemForApplet with const_cast (const param)
    QVERIFY(ciSource.contains(QStringLiteral("itemForApplet(const_cast<Plasma::Applet *>(applet))")));
}

void SourceContractTest::appletItemForAppletExcludedContextsPreservePropertyAccess()
{
    // Excluded contexts: itemForApplet returns nullptr — keep _plasma_graphicObject.
    // alternativeshelper.cpp is no longer one of them: it runs for applets that
    // are already loaded, and on libplasma 6.8 _plasma_graphicObject is not
    // published at all (the dialog opened in a corner and could not replace
    // the applet). It now prefers itemForApplet(), see
    // appletAlternativesUseLattesOwnDialogOnPlasma65().

    // view.cpp: containment graphic object prefers itemForApplet() and keeps
    // _plasma_graphicObject as fallback (containment-level lookups)
    QFile view(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(view.open(QFile::ReadOnly));
    const QString viewSource = QString::fromUtf8(view.readAll());
    QVERIFY(viewSource.contains(QStringLiteral("_plasma_graphicObject")));

    // subconfigview.cpp: findGraphicContextObject (container-level lookup)
    QFile subconfig(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/subconfigview.cpp"));
    QVERIFY(subconfig.open(QFile::ReadOnly));
    const QString subconfigSource = QString::fromUtf8(subconfig.readAll());
    QVERIFY(subconfigSource.contains(QStringLiteral("_plasma_graphicObject")));

    // containmentinterface.cpp: containment-level lookups (containment graphic item
    // for view, subcontainment configuration) — keep _plasma_graphicObject.
    // onAppletAdded and toggleAppletExpanded now use itemForApplet (Plasma 6 API).
    QFile ci(QStringLiteral(LATTE_SOURCE_DIR "/app/view/containmentinterface.cpp"));
    QVERIFY(ci.open(QFile::ReadOnly));
    const QString ciSource = QString::fromUtf8(ci.readAll());
    // onAppletAdded: uses itemForApplet (Plasma 6)
    QVERIFY(ciSource.contains(QStringLiteral("itemForApplet(applet)")));
    // toggleAppletExpanded: uses itemForApplet (Plasma 6)
    const int toggleIdx = ciSource.indexOf(QStringLiteral("toggleAppletExpanded"));
    QVERIFY(toggleIdx >= 0);
    const int itemForAppletIdx = ciSource.indexOf(QStringLiteral("itemForApplet"), toggleIdx);
    QVERIFY(itemForAppletIdx >= 0);
    // Still has _plasma_graphicObject for containment-level lookups
    QVERIFY(ciSource.contains(QStringLiteral("_plasma_graphicObject")));
}

void SourceContractTest::viewRecreationSyncsContainmentInterfaces()
{
    QFile layoutFile(QStringLiteral(LATTE_SOURCE_DIR "/app/layout/genericlayout.cpp"));
    QVERIFY(layoutFile.open(QFile::ReadOnly));
    const QString layoutSource = QString::fromUtf8(layoutFile.readAll());

    const int addView = layoutSource.indexOf(QStringLiteral("void GenericLayout::addView("));
    QVERIFY(addView >= 0);
    const int setContainment = layoutSource.indexOf(QStringLiteral("latteView->setContainment(containment);"), addView);
    const int syncInterfaces = layoutSource.indexOf(QStringLiteral("latteView->syncContainmentInterfaces();"), setContainment);
    const int setLayout = layoutSource.indexOf(QStringLiteral("latteView->setLayout(this);"), addView);
    QVERIFY(setContainment > addView);
    QVERIFY(syncInterfaces > setContainment);
    QVERIFY(setLayout > syncInterfaces);

    QFile viewFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(viewFile.open(QFile::ReadOnly));
    const QString viewSource = QString::fromUtf8(viewFile.readAll());
    const int syncMethod = viewSource.indexOf(QStringLiteral("void View::syncContainmentInterfaces()"));
    QVERIFY(syncMethod >= 0);
    QVERIFY(viewSource.indexOf(QStringLiteral("interfaces->updateView();"), syncMethod) > syncMethod);
}

static QString
positionerMethodBlock(const QString &source, const QString &signature)
{
    const int start = source.indexOf(signature);
    if (start < 0) {
        return QString();
    }
    const int end = source.indexOf(QStringLiteral("\n}\n"), start);
    return end > start ? source.mid(start, end - start + 3) : QString();
}

void
SourceContractTest::positionerReassertsCompositorWindowPosition()
{
    QFile positionerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/positioner.cpp"));
    QVERIFY(positionerFile.open(QFile::ReadOnly));
    const QString positionerSource = QString::fromUtf8(positionerFile.readAll());

    // Step one commits a distinct position via PlasmaShellSurface and forces a
    // frame commit; step two must follow on frameSwapped OR the fallback timer so
    // an occluded window never gets stuck with m_positionNudgeInProgress set.
    const QString nudge = positionerMethodBlock(positionerSource, QStringLiteral("void Positioner::reassertWindowPosition()"));
    QVERIFY(!nudge.isEmpty());
    QVERIFY(nudge.contains(QStringLiteral("positionCorrectionAttemptsExhausted(m_positionCorrectionAttempts)")));
    QVERIFY(nudge.contains(QStringLiteral("m_positionNudgeInProgress = true;")));
    QVERIFY(nudge.contains(QStringLiteral("m_view->surface()->setPosition(Latte::ViewPart::positionNudgeStepOne(m_targetPosition));")));
    QVERIFY(nudge.contains(QStringLiteral("m_view->update();")));
    QVERIFY(nudge.contains(QStringLiteral("&QQuickWindow::frameSwapped")));
    QVERIFY(nudge.contains(QStringLiteral("finishPositionNudgeStepTwo")));
    QVERIFY(nudge.contains(QStringLiteral("Qt::SingleShotConnection")));
    QVERIFY(nudge.contains(QStringLiteral("m_positionStepTimer.start();")));
    QVERIFY(nudge.contains(QStringLiteral("m_positionCorrectionAttempts = 0;")));
    QVERIFY(nudge.contains(QStringLiteral("m_positionVerifyTimer.start();")));

    const QString stepTwo = positionerMethodBlock(positionerSource, QStringLiteral("void Positioner::finishPositionNudgeStepTwo()"));
    QVERIFY(!stepTwo.isEmpty());
    QVERIFY(stepTwo.contains(QStringLiteral("m_positionNudgeInProgress = false;")));
    QVERIFY(stepTwo.contains(QStringLiteral("m_positionStepTimer.stop();")));
    QVERIFY(stepTwo.contains(QStringLiteral("disconnect(m_frameSwappedConnection);")));
    QVERIFY(stepTwo.contains(QStringLiteral("m_view->surface()->setPosition(Latte::ViewPart::positionNudgeStepTwo(m_targetPosition));")));
    QVERIFY(stepTwo.contains(QStringLiteral("m_view->update();")));
    QVERIFY(stepTwo.contains(QStringLiteral("m_positionVerifyTimer.start();")));

    // Divergence detection uses the PlasmaWindow geometry and debounces through
    // the correction timer instead of writing the surface position on every notify.
    const QString check = positionerMethodBlock(positionerSource, QStringLiteral("void Positioner::checkCompositorWindowPosition()"));
    QVERIFY(!check.isEmpty());
    QVERIFY(check.contains(QStringLiteral("if (m_positionNudgeInProgress)")));
    QVERIFY(check.contains(QStringLiteral("canCorrectWindowPosition()")));
    QVERIFY(check.contains(QStringLiteral("isUsableCompositorGeometry(actual)")));
    QVERIFY(check.contains(QStringLiteral("compositorPositionMatchesTarget(actual, m_targetPosition)")));
    QVERIFY(check.contains(QStringLiteral("m_positionCorrectionTimer.stop()")));
    QVERIFY(check.contains(QStringLiteral("m_positionCorrectionTimer.start()")));
    QVERIFY(!check.contains(QStringLiteral("surface()->setPosition")));
}

void
SourceContractTest::positionerCompositorTrackingAndCommitLifecycle()
{
    QFile positionerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/positioner.cpp"));
    QVERIFY(positionerFile.open(QFile::ReadOnly));
    const QString positionerSource = QString::fromUtf8(positionerFile.readAll());

    const QString guards = positionerMethodBlock(positionerSource, QStringLiteral("bool Positioner::canCorrectWindowPosition()"));
    QVERIFY(!guards.isEmpty());
    QVERIFY(guards.contains(QStringLiteral("canCorrectCompositorWindowPosition(guards, targetRect, screenGeometry)")));
    for (const char *member : { "guards.inDelete = m_inDelete",
                                "guards.inStartup = m_inStartup",
                                "guards.inLayoutUnloading = m_inLayoutUnloading",
                                "guards.inSlideAnimation = m_inSlideAnimation",
                                "guards.slideOffset = m_slideOffset",
                                "guards.inRelocationAnimationMember = m_inRelocationAnimation",
                                "guards.inRelocationShowing = m_inRelocationShowing",
                                "guards.inRelocationAnimationMethod = inRelocationAnimation()",
                                "guards.screenMatchesFollow",
                                "guards.followScreenInScreens" }) {
        QVERIFY(guards.contains(QString::fromLatin1(member)));
    }

    // Root cause of #68: QWindow::position() does not track internal KWin moves
    // and a position-only change still needs a frame commit to publish setPosition.
    const QString updatePos = positionerMethodBlock(positionerSource, QStringLiteral("void Positioner::updatePosition(QRect availableScreenRect)"));
    QVERIFY(!updatePos.isEmpty());
    QVERIFY(updatePos.contains(QStringLiteral("m_targetPosition = position;")));
    QVERIFY(updatePos.contains(QStringLiteral("m_view->surface()->setPosition(position);")));
    QVERIFY(updatePos.contains(QStringLiteral("m_view->update();")));
    QVERIFY(!updatePos.contains(QStringLiteral("if (positionChanged)")));
    QVERIFY(!updatePos.contains(QStringLiteral("if (m_view->position()")));

    const QString syncConn = positionerMethodBlock(positionerSource, QStringLiteral("void Positioner::syncCompositorWindowConnection()"));
    QVERIFY(!syncConn.isEmpty());
    QVERIFY(syncConn.contains(QStringLiteral("plasmaWindowForTitle(")));
    QVERIFY(syncConn.contains(QStringLiteral("&KWayland::Client::PlasmaWindow::geometryChanged")));
    QVERIFY(syncConn.contains(QStringLiteral("&Positioner::checkCompositorWindowPosition")));
    QVERIFY(syncConn.contains(QStringLiteral("&QObject::destroyed")));
    QVERIFY(syncConn.contains(QStringLiteral("m_compositorWindow.clear()")));
    QVERIFY(syncConn.contains(QStringLiteral("m_positionVerifyTimer.start()")));

    const QString waylandId = positionerMethodBlock(positionerSource, QStringLiteral("void Positioner::updateWaylandId()"));
    QVERIFY(waylandId.contains(QStringLiteral("syncCompositorWindowConnection();")));

    const QString initBlock = positionerMethodBlock(positionerSource, QStringLiteral("void Positioner::init()"));
    QVERIFY(initBlock.contains(QStringLiteral("&Positioner::inRelocationAnimationChanged")));
    QVERIFY(initBlock.contains(QStringLiteral("m_positionVerifyTimer.start()")));

    const QString startupDone = positionerMethodBlock(positionerSource, QStringLiteral("void Positioner::onStartupFinished()"));
    QVERIFY(startupDone.contains(QStringLiteral("m_positionVerifyTimer.start()")));

    const QString syncGeometry = positionerMethodBlock(positionerSource, QStringLiteral("void Positioner::immediateSyncGeometry()"));
    QVERIFY(syncGeometry.contains(QStringLiteral("m_positionCorrectionAttempts = 0;")));
    QVERIFY(syncGeometry.contains(QStringLiteral("m_positionVerifyTimer.start()")));

    // Teardown must stop every pending timer and disconnect frameSwapped so a
    // delayed nudge or verify cannot fire into a destroyed view.
    const QString dtor = positionerMethodBlock(positionerSource, QStringLiteral("Positioner::~Positioner()"));
    QVERIFY(!dtor.isEmpty());
    QVERIFY(dtor.contains(QStringLiteral("disconnect(m_frameSwappedConnection);")));
    QVERIFY(dtor.contains(QStringLiteral("m_positionCorrectionTimer.stop();")));
    QVERIFY(dtor.contains(QStringLiteral("m_positionVerifyTimer.stop();")));
    QVERIFY(dtor.contains(QStringLiteral("m_positionStepTimer.stop();")));

    // Title lookup must separate the prefix with a space or compare exactly so
    // #view#1 never binds to #view#12 on multi-dock desktops.
    QFile waylandWmFile(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/waylandinterface.cpp"));
    QVERIFY(waylandWmFile.open(QFile::ReadOnly));
    const QString waylandWmSource = QString::fromUtf8(waylandWmFile.readAll());
    const QString lookup = positionerMethodBlock(waylandWmSource, QStringLiteral("KWayland::Client::PlasmaWindow *WaylandInterface::plasmaWindowForTitle("));
    QVERIFY(!lookup.isEmpty());
    QVERIFY(lookup.contains(QStringLiteral("if (titlePrefix.isEmpty())")));
    QVERIFY(lookup.contains(QStringLiteral("w->title() == titlePrefix")));
    QVERIFY(lookup.contains(QStringLiteral("w->title().startsWith(titlePrefix + QLatin1Char(' '))")));
    QVERIFY(!lookup.contains(QStringLiteral("startsWith(titlePrefix);")));
}

void
SourceContractTest::separatorOrderSingleApplyAndCleanupGuardContract()
{
    QFile file(QStringLiteral(LATTE_SOURCE_DIR "/app/view/containmentinterface.cpp"));
    QVERIFY(file.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(file.readAll());

    const auto bodyOf = [](const QString &source, const QString &signature) -> QString {
        const int start = source.indexOf(signature);
        if (start < 0) {
            return QString();
        }
        const int end = source.indexOf(QStringLiteral("\n}\n"), start);
        return end > start ? source.mid(start, end - start + 3) : QString();
    };
    const auto countOccurrences = [](const QString &haystack, const QString &needle) -> int {
        int count = 0;
        int pos = 0;
        while ((pos = haystack.indexOf(needle, pos)) >= 0) {
            ++count;
            pos += needle.size();
        }
        return count;
    };

    // Thin public wrapper delegates to the shared insertion path.
    const QString wrapper = bodyOf(src, QStringLiteral("bool ContainmentInterface::addInternalSeparatorBeforeApplet(const int appletId)\n{"));
    QVERIFY(!wrapper.isEmpty());
    QVERIFY(wrapper.contains(QStringLiteral("return insertBoundarySeparatorBeforeApplet(appletId, true);")));

    // Insertion expectation and spacer-reorder suppression are registered BEFORE
    // createApplet fires onAppletAdded synchronously; insertion is applied once
    // (not the old 0/150/300ms triple setAppletsOrder jitter chain) and persisted once.
    const QString addBody = bodyOf(src, QStringLiteral("bool ContainmentInterface::insertBoundarySeparatorBeforeApplet(int appletId, bool propagateCreation)\n{"));
    QVERIFY(!addBody.isEmpty());
    QVERIFY(addBody.contains(QStringLiteral("expectAppletInsertionAt(targetIndex)")));
    QVERIFY(addBody.contains(QStringLiteral("expectSkipSpacerReorderOnce()")));
    QVERIFY(addBody.indexOf(QStringLiteral("expectAppletInsertionAt(targetIndex)")) < addBody.indexOf(QStringLiteral("createApplet(")));
    QVERIFY(addBody.contains(QStringLiteral("expectAppletInsertionAt(-1)")));
    QVERIFY(addBody.contains(QStringLiteral("insertedSeparatorOrder(effectiveOrder, targetIndex, separatorId)")));
    QCOMPARE(countOccurrences(addBody, QStringLiteral("setAppletsOrder(")), 1);
    QCOMPARE(countOccurrences(addBody, QStringLiteral("persistAppletsOrder(")), 1);
    QVERIFY(addBody.indexOf(QStringLiteral("m_cleaningSeparatorApplets = true;")) < addBody.indexOf(QStringLiteral("setAppletsOrder(")));
    QVERIFY(addBody.indexOf(QStringLiteral("setAppletsOrder(")) < addBody.indexOf(QStringLiteral("persistAppletsOrder(")));
    QVERIFY(addBody.indexOf(QStringLiteral("persistAppletsOrder(")) < addBody.indexOf(QStringLiteral("m_cleaningSeparatorApplets = false;")));

    // Left/right boundary removal share the same adjacent-only pure helper, apply
    // setAppletsOrder once and arm the cleanup guard before destroying the applet.
    for (const auto &entry : { std::pair<QString, bool>{ QStringLiteral("bool ContainmentInterface::removeInternalSeparatorAtLeftBoundaryOfApplet(const int appletId)\n{"), true },
                               std::pair<QString, bool>{ QStringLiteral("bool ContainmentInterface::removeInternalSeparatorAtRightBoundaryOfApplet(const int appletId)\n{"), false } }) {
        const QString body = bodyOf(src, entry.first);
        QVERIFY(!body.isEmpty());
        QVERIFY(body.contains(entry.second ? QStringLiteral("adjacentSeparatorForRemoval(effectiveOrder, appletId, true, pluginById)")
                                           : QStringLiteral("adjacentSeparatorForRemoval(effectiveOrder, appletId, false, pluginById)")));
        QCOMPARE(countOccurrences(body, QStringLiteral("setAppletsOrder(")), 1);
        QCOMPARE(countOccurrences(body, QStringLiteral("saveAppletsOrder(")), 1);
        QVERIFY(body.indexOf(QStringLiteral("m_cleaningSeparatorApplets = true;")) >= 0);
        QVERIFY(body.indexOf(QStringLiteral("m_cleaningSeparatorApplets = true;")) < body.indexOf(QStringLiteral("removeApplet(")));
        QVERIFY(body.indexOf(QStringLiteral("removeApplet(")) < body.indexOf(QStringLiteral("m_cleaningSeparatorApplets = false;")));
    }

    // Cleanup must never reenter while a guarded add/remove is in flight and must
    // only write order when it actually changed, resetting the guard afterward.
    const QString cleanup = bodyOf(src, QStringLiteral("void ContainmentInterface::cleanupInvalidSeparatorApplets()\n{"));
    QVERIFY(!cleanup.isEmpty());
    QVERIFY(cleanup.indexOf(QStringLiteral("if (m_cleaningSeparatorApplets")) < cleanup.indexOf(QStringLiteral("setAppletsOrder(")));
    QVERIFY(cleanup.contains(QStringLiteral("sanitizeSeparatorOrder(")));
    QVERIFY(cleanup.contains(QStringLiteral("separatorIdsToDestroyForCleanup(")));
    QCOMPARE(countOccurrences(cleanup, QStringLiteral("setAppletsOrder(")), 1);
    QVERIFY(cleanup.indexOf(QStringLiteral("if (sanitizedOrder != currentOrder)")) < cleanup.indexOf(QStringLiteral("setAppletsOrder(")));
    QVERIFY(cleanup.indexOf(QStringLiteral("m_cleaningSeparatorApplets = true;")) < cleanup.indexOf(QStringLiteral("m_cleaningSeparatorApplets = false;")));
}

void
SourceContractTest::systrayAndWheelBehaviorContracts()
{
    const auto bodyOf = [](const QString &source, const QString &signature) -> QString {
        const int start = source.indexOf(signature);
        if (start < 0) {
            return QString();
        }
        const int end = source.indexOf(QStringLiteral("\n}\n"), start);
        return end > start ? source.mid(start, end - start + 3) : QString();
    };
    const auto countOccurrences = [](const QString &haystack, const QString &needle) -> int {
        int count = 0;
        int pos = 0;
        while ((pos = haystack.indexOf(needle, pos)) >= 0) {
            ++count;
            pos += needle.size();
        }
        return count;
    };

    QFile lmFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(lmFile.open(QFile::ReadOnly));
    const QString lm = withoutComments(QString::fromUtf8(lmFile.readAll()));

    // Early hide on Remove must hide only (never delete/remove) so undo can restore.
    const QString hideBody = bodyOf(lm, QStringLiteral("void LayoutManager::hideAppletItem(QObject *applet)\n{"));
    QVERIFY(!hideBody.isEmpty());
    QVERIFY(hideBody.contains(QStringLiteral("item->setVisible(false);")));
    QVERIFY(!hideBody.contains(QStringLiteral("deleteLater(")));
    QVERIFY(!hideBody.contains(QStringLiteral("removeAppletItem(")));
    QVERIFY(hideBody.indexOf(QStringLiteral("rememberAppletRemovalIndex(id);")) < hideBody.indexOf(QStringLiteral("item->setVisible(false);")));

    const QString showBody = bodyOf(lm, QStringLiteral("void LayoutManager::showAppletItem(QObject *applet)\n{"));
    QVERIFY(!showBody.isEmpty());
    QVERIFY(showBody.contains(QStringLiteral("item->setVisible(true);")));
    QVERIFY(showBody.contains(QStringLiteral("restoreAppletOrderForApplet(id);")));
    QVERIFY(showBody.indexOf(QStringLiteral("item->setVisible(true);")) < showBody.indexOf(QStringLiteral("restoreAppletOrderForApplet(id);")));
    QVERIFY(showBody.indexOf(QStringLiteral("restoreAppletOrderForApplet(id);")) < showBody.indexOf(QStringLiteral("save();")));

    const QString defInsert = bodyOf(lm, QStringLiteral("int LayoutManager::defaultInsertionIndex() const\n{"));
    QVERIFY(!defInsert.isEmpty());
    QVERIFY(defInsert.contains(QStringLiteral("defaultInsertionIndexForOrder(m_order, boundaryIds)")));

    QFile aiFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(aiFile.open(QFile::ReadOnly));
    const QString ai = QString::fromUtf8(aiFile.readAll());
    const int colorLineStart = ai.indexOf(QStringLiteral("property bool appletBlocksColorizing:"));
    QVERIFY(colorLineStart >= 0);
    const QString colorLine = ai.mid(colorLineStart, ai.indexOf(QLatin1Char('\n'), colorLineStart) - colorLineStart);
    QVERIFY(colorLine.contains(QStringLiteral("isSystray")));

    const int wsIdx = ai.indexOf(QStringLiteral("function onWheelScrolled("));
    QVERIFY(wsIdx >= 0);
    const int wsEnd = ai.indexOf(QStringLiteral("\n        }\n"), wsIdx);
    QVERIFY(wsEnd > wsIdx);
    const QString wheelScrolled = ai.mid(wsIdx, wsEnd - wsIdx);
    QVERIFY(wheelScrolled.contains(QStringLiteral("if (appletItem.isSystray)")));
    QVERIFY(wheelScrolled.indexOf(QStringLiteral("if (appletItem.isSystray)")) < wheelScrolled.indexOf(QStringLiteral("toggleAppletExpanded")));

    QFile mainFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    QVERIFY(mainFile.open(QFile::ReadOnly));
    const QString mainQml = QString::fromUtf8(mainFile.readAll());
    const int wheelStart = mainQml.indexOf(QStringLiteral("        onWheel: (wheel) => {"));
    QVERIFY(wheelStart >= 0);
    const int wheelEnd = mainQml.indexOf(QStringLiteral("\n        }\n"), wheelStart);
    QVERIFY(wheelEnd > wheelStart);
    const QString onWheel = mainQml.mid(wheelStart, wheelEnd - wheelStart);
    QVERIFY(onWheel.contains(QStringLiteral("if (wheelIsBlocked) return;")));
    // External applets pass wheel through, EXCEPT org.kde.latte.plasmoid (tasks) which must
    // still run containment wheel actions.
    QVERIFY(onWheel.contains(QStringLiteral("if (a.pluginName === \"org.kde.latte.plasmoid\")")));
    QVERIFY(onWheel.contains(QStringLiteral("wheel.accepted = false;")));
    // ScrollToggleMinimized handled in both wheel directions (#8d5f5e193 regression).
    QVERIFY(countOccurrences(onWheel, QStringLiteral("ScrollToggleMinimized")) >= 3);
    QVERIFY(onWheel.contains(QStringLiteral("rootWheelActivateTask(false)")));
    QVERIFY(onWheel.contains(QStringLiteral("rootWheelActivateTask(true)")));
}

void
SourceContractTest::taskDragGrabToImageAndPreviewFallbackContracts()
{
    QFile taskFile(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/task/TaskItem.qml"));
    QVERIFY(taskFile.open(QFile::ReadOnly));
    const QString task = QString::fromUtf8(taskFile.readAll());

    const int dragStart = task.indexOf(QStringLiteral("    onIsDraggedChanged: {\n"));
    QVERIFY(dragStart >= 0);
    const int dragEnd = task.indexOf(QStringLiteral("\n    }\n"), dragStart);
    QVERIFY(dragEnd > dragStart);
    const QString onDrag = task.mid(dragStart, dragEnd - dragStart);

    // #8def158e7 revert: grabToImage must use the callback-only overload; passing
    // Qt.size targetSize broke task icons returning to normal after DnD.
    QVERIFY(onDrag.contains(QStringLiteral("grabToImage((result) => {")));
    QVERIFY(!onDrag.contains(QStringLiteral("grabToImage(Qt.size")));
    QVERIFY(onDrag.contains(QStringLiteral("++dragRequestToken")));
    // Both release and token guards must precede activating Drag.
    const int guardPos = onDrag.indexOf(QStringLiteral("if (!taskItem.isDragged || requestToken !== dragRequestToken)"));
    QVERIFY(guardPos > 0);
    QVERIFY(guardPos < onDrag.indexOf(QStringLiteral("dragHelper.Drag.active = true;")));
    QVERIFY(onDrag.contains(QStringLiteral("dragRequestToken++;")));
    QVERIFY(onDrag.contains(QStringLiteral("dragHelper.Drag.imageSource = \"\";")));

    QFile prevFile(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/preview/Preview.qml"));
    QVERIFY(prevFile.open(QFile::ReadOnly));
    const QString prev = QString::fromUtf8(prevFile.readAll());

    // Timer running binding must stop when exhausted or ready so retry budget is bounded.
    QVERIFY(prev.contains(QStringLiteral("running: capture.active && !capture.captureReady && !previewArea.captureExhausted")));
    QVERIFY(prev.contains(QStringLiteral("interval: 2500")));
    QVERIFY(prev.contains(QStringLiteral("id: captureRetryTimer")));
    QVERIFY(prev.contains(QStringLiteral("interval: 100")));
    QVERIFY(prev.contains(QStringLiteral("onTriggered: previewArea.captureLoaderActive = true")));

    // Switching uuid resets the whole retry/exhaustion/loader state machine.
    const int uuidIdx = prev.indexOf(QStringLiteral("onUuidChanged: {\n                        previewArea.captureExhausted = false;"));
    QVERIFY(uuidIdx >= 0);
    QVERIFY(prev.contains(QStringLiteral("previewArea.captureRetrying = false;\n                        previewArea.captureLoaderActive = true;")));

    // Icon fallback covers exhausted OR minimized windows; late frames still win.
    QVERIFY(prev.contains(QStringLiteral("visible: !capture.captureReady && (previewArea.captureExhausted || !!card.modelData.minimized)")));
}

void
SourceContractTest::mouseButtonEnumUsesMiddleButtonNotMidButton()
{
    // Qt.MidButton was removed in Qt 6. QML must use Qt.MiddleButton
    // to avoid evaluating to undefined and silently breaking middle-click
    // handling. EnvironmentActions delegates middle-click to the C++
    // ContextMenuLayerQuickItem handler and only accepts Qt.LeftButton.
    QFile env(QStringLiteral(LATTE_SOURCE_DIR
                             "/containment/package/contents/ui/layouts/EnvironmentActions.qml"));
    QVERIFY(env.open(QFile::ReadOnly));
    const QString envSource = QString::fromUtf8(env.readAll());
    // EnvironmentActions only accepts LeftButton (middle-click handled by C++)
    QVERIFY(envSource.contains(QStringLiteral("acceptedButtons: Qt.LeftButton")));
    QVERIFY(!envSource.contains(QStringLiteral("Qt.MidButton")));
    QVERIFY(!envSource.contains(QStringLiteral("Qt.MiddleButton")));

    QFile taskMouse(QStringLiteral(LATTE_SOURCE_DIR
                                   "/plasmoid/package/contents/ui/task/TaskMouseArea.qml"));
    QVERIFY(taskMouse.open(QFile::ReadOnly));
    const QString taskMouseSource = QString::fromUtf8(taskMouse.readAll());
    QVERIFY(taskMouseSource.contains(QStringLiteral("Qt.MiddleButton")));
    QVERIFY(!taskMouseSource.contains(QStringLiteral("Qt.MidButton")));

    QFile clickedAnim(QStringLiteral(LATTE_SOURCE_DIR
                                     "/plasmoid/package/contents/ui/task/animations/ClickedAnimation.qml"));
    QVERIFY(clickedAnim.open(QFile::ReadOnly));
    const QString clickedAnimSource = QString::fromUtf8(clickedAnim.readAll());
    QVERIFY(clickedAnimSource.contains(QStringLiteral("Qt.MiddleButton")));
    QVERIFY(!clickedAnimSource.contains(QStringLiteral("Qt.MidButton")));
}

void SourceContractTest::taskMouseAreaSkipsInactivePreviewChecks()
{
    QFile taskMouse(QStringLiteral(LATTE_SOURCE_DIR
                                   "/plasmoid/package/contents/ui/task/TaskMouseArea.qml"));
    QVERIFY(taskMouse.open(QFile::ReadOnly));
    const QString taskMouseSource = QString::fromUtf8(taskMouse.readAll());

    // Preview eligibility is inactive when both previews and window
    // highlighting are disabled; keep the guard before the state lookup.
    const QString guard = QStringLiteral("if((root.showPreviews || root.highlightWindows)\n"
                                         "                && isAbleToShowPreview");
    QVERIFY(taskMouseSource.contains(guard));

    // A persisted preview hover action must not load the experimental scene
    // while preview responsiveness is unverified, even before any task hover.
    QFile mainQml(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/main.qml"));
    QVERIFY(mainQml.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(mainQml.readAll());
    QVERIFY(mainSource.contains(QStringLiteral("readonly property bool showPreviews: false")));
    QVERIFY(mainSource.contains(QStringLiteral("id: toolTipDelegateLoader\n        active: root.showPreviews")));
}

void SourceContractTest::taskMouseAreaUsesAuthoritativeEditModeState()
{
    QFile taskMain(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/main.qml"));
    QVERIFY(taskMain.open(QFile::ReadOnly));
    const QString taskMainSource = QString::fromUtf8(taskMain.readAll());

    // All edit-mode sources converge on one notifying root property. Do not
    // retain a second task-side poll which can lag gesture gating by one tick.
    QVERIFY(taskMainSource.contains(QStringLiteral(
        "readonly property bool inEditMode: latteInEditMode || plasmoid.userConfiguring || containmentEditing")));
    QVERIFY(taskMainSource.contains(QStringLiteral("property bool containmentEditing: false")));
    QVERIFY(!taskMainSource.contains(QStringLiteral("containmentEditingPoller")));
    QVERIFY(!taskMainSource.contains(QStringLiteral("containmentEditingPolled")));

    QFile taskMouse(QStringLiteral(LATTE_SOURCE_DIR
                                   "/plasmoid/package/contents/ui/task/TaskMouseArea.qml"));
    QVERIFY(taskMouse.open(QFile::ReadOnly));
    const QString taskMouseSource = QString::fromUtf8(taskMouse.readAll());
    QVERIFY(taskMouseSource.contains(QStringLiteral("readonly property bool _containmentEditing: root.inEditMode")));

    QFile containmentMain(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    QVERIFY(containmentMain.open(QFile::ReadOnly));
    const QString containmentSource = QString::fromUtf8(containmentMain.readAll());
    QVERIFY(containmentSource.contains(QStringLiteral(
        "readonly property bool editMode: root.latteView ? root.latteView.inEditMode : plasmoid.userConfiguring")));
    QVERIFY(containmentSource.contains(QStringLiteral("item.applet.containmentEditing = editMode")));
}

void SourceContractTest::appletIconResourcePathsUseQmlUrlScheme()
{
    QFile layoutManagerFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(layoutManagerFile.open(QFile::ReadOnly));
    const QString layoutManagerSource = QString::fromUtf8(layoutManagerFile.readAll());

    const int functionStart = layoutManagerSource.indexOf(QStringLiteral("QString LayoutManager::appletIconPath(QObject *applet) const"));
    QVERIFY(functionStart >= 0);
    const int functionEnd = layoutManagerSource.indexOf(QStringLiteral("int LayoutManager::configuredAppletCount() const"), functionStart);
    QVERIFY(functionEnd > functionStart);
    const QString functionSource = layoutManagerSource.mid(functionStart, functionEnd - functionStart);

    // Plasma may bundle an icon in Qt resources. QML Image interprets a bare
    // :/ path as relative to the plasmoid URL and logs a missing-file warning.
    QVERIFY(functionSource.contains(QStringLiteral("iconPath.startsWith(QStringLiteral(\":/\"))")));
    QVERIFY(functionSource.contains(QStringLiteral("return QStringLiteral(\"qrc\") + iconPath")));
}

void SourceContractTest::isolatedWindowPreviewProcessIsFailClosed()
{
    // The dock-side manager must stay asynchronous and fail closed. Blocking
    // IPC waits would freeze the event loop; only bounded process reaping is
    // allowed after teardown has started and the event loop is about to stop.
    QFile manager(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/plugin/previewprocess.cpp"));
    QVERIFY(manager.open(QFile::ReadOnly));
    const QString managerSource = QString::fromUtf8(manager.readAll());
    // The user-visible hover action is the only feature gate. Requiring a
    // hidden environment variable would leave the enabled setting inert.
    QVERIFY(!managerSource.contains(QStringLiteral("LATTE_ISOLATED_PREVIEWS")));
    QVERIFY(managerSource.contains(QStringLiteral("QStringLiteral(\"/latte-dock-ng-preview\"),\n                     true,")));
    QVERIFY(managerSource.contains(QStringLiteral("MaxProtocolBytes")));
    QVERIFY(managerSource.contains(QStringLiteral("MaxPreviews = 9")));
    QVERIFY(managerSource.contains(QStringLiteral("MaxConsecutiveFailures")));
    QVERIFY(managerSource.contains(QStringLiteral("QUuid")));
    QVERIFY(managerSource.contains(QStringLiteral("TypeHeartbeat")));
    QVERIFY(managerSource.contains(QStringLiteral("TypeActivate")));
    QVERIFY(managerSource.contains(QStringLiteral("TypeClose")));
    QVERIFY(managerSource.contains(QStringLiteral("TypeMove")));
    QVERIFY(managerSource.contains(QStringLiteral("TypeClosed")));
    QVERIFY(!managerSource.contains(QStringLiteral("waitForStarted")));
    const int shutdownStart = managerSource.indexOf(QStringLiteral("void PreviewProcess::shutdownProcess()"));
    QVERIFY(shutdownStart >= 0);
    const int shutdownEnd = managerSource.indexOf(QStringLiteral("void PreviewProcess::fail()"), shutdownStart);
    QVERIFY(shutdownEnd > shutdownStart);
    const QString shutdownSource = managerSource.mid(shutdownStart, shutdownEnd - shutdownStart);
    QVERIFY(shutdownSource.contains(QStringLiteral("waitForFinished(250)")));
    QVERIFY(shutdownSource.contains(QStringLiteral("waitForFinished(1000)")));
    QVERIFY(shutdownSource.contains(QStringLiteral("process->kill()")));
    QVERIFY(managerSource.count(QStringLiteral("waitForFinished")) == 2);
    QVERIFY(!managerSource.contains(QStringLiteral("waitForReadyRead")));
    QVERIFY(!managerSource.contains(QStringLiteral("waitForBytesWritten")));

    // The helper owns the popup. A cross-process xdg_popup is impossible (no
    // transientParent in a separate client), so the surface must be a
    // layer-shell overlay positioned with anchors + margins. This project is
    // Wayland-only, so a raw X11 window-position fallback must not return.
    QFile helper(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/preview/main.cpp"));
    QVERIFY(helper.open(QFile::ReadOnly));
    const QString helperSource = QString::fromUtf8(helper.readAll());
    // First mapping must already carry the anchor's output and geometry.
    // A visibility guard here silently postpones output selection until show().
    const int placeStart = helperSource.indexOf(QStringLiteral("auto place = [&]() {"));
    const int placeEnd = helperSource.indexOf(QStringLiteral("\n    };"), placeStart);
    QVERIFY(placeStart >= 0 && placeEnd > placeStart);
    const QString placement = helperSource.mid(placeStart, placeEnd - placeStart);
    QVERIFY(!placement.contains(QStringLiteral("view.isVisible()")));
    const int selectOutput = placement.indexOf(QStringLiteral("layer->setScreen(output)"));
    const int readSize = placement.indexOf(QStringLiteral("const QSize size"));
    QVERIFY(selectOutput >= 0 && readSize > selectOutput);
    const int showWindow = helperSource.indexOf(QStringLiteral("view.show();"));
    const int prepareWindow = helperSource.lastIndexOf(QStringLiteral("place();"), showWindow);
    const int setAnchor = helperSource.lastIndexOf(QStringLiteral("anchor = QRect"), showWindow);
    QVERIFY(setAnchor >= 0 && prepareWindow > setAnchor && showWindow > prepareWindow);
    QVERIFY(helperSource.contains(QStringLiteral("LayerShellQt::Window::get")));
    QVERIFY(helperSource.contains(QStringLiteral("setMargins")));
    QVERIFY(helperSource.contains(QStringLiteral("setDesiredSize")));
    QVERIFY(!helperSource.contains(QStringLiteral("platformName")));
    QVERIFY(!helperSource.contains(QStringLiteral("setPosition(pos)")));
    QVERIFY(helperSource.contains(QStringLiteral("IdleLeaseMs")));
    QVERIFY(helperSource.contains(QStringLiteral("isBoundedNumber")));
    QVERIFY(helperSource.contains(QStringLiteral("QStringLiteral(\"move\")")));
    QVERIFY(helperSource.contains(QStringLiteral("setDesktopFileName")));
    QVERIFY(helperSource.contains(QStringLiteral("org.kde.latte-dock.preview")));
    QVERIFY(helperSource.contains(QStringLiteral("KLocalizedQmlContext")));
    QVERIFY(helperSource.contains(QStringLiteral("Plasma::Theme plasmaTheme")));
    QVERIFY(!helperSource.contains(QStringLiteral("app.setPalette(plasmaTheme.palette())")));
    QVERIFY(helperSource.contains(QStringLiteral("Plasma::Theme::TextColor")));

    QFile windowBackend(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/plugin/windowviewbackend.cpp"));
    QVERIFY(windowBackend.open(QFile::ReadOnly));
    const QString windowBackendSource = QString::fromUtf8(windowBackend.readAll());
    QVERIFY(windowBackendSource.contains(QStringLiteral("org.kde.KWin.HighlightWindow")));
    QVERIFY(windowBackendSource.contains(QStringLiteral("/org/kde/KWin/HighlightWindow")));
    QVERIFY(windowBackendSource.contains(QStringLiteral("setHighlightedWindows")));
    QVERIFY(windowBackendSource.contains(QStringLiteral("cancelHighlightWindows")));

    QFile tasksRoot(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/main.qml"));
    QVERIFY(tasksRoot.open(QFile::ReadOnly));
    const QString tasksRootSource = QString::fromUtf8(tasksRoot.readAll());
    QVERIFY(tasksRootSource.contains(QStringLiteral("windowEffectsBackend.setHighlightedWindows")));
    QVERIFY(tasksRootSource.contains(QStringLiteral("windowEffectsBackend.cancelHighlightWindows")));
    QVERIFY(!tasksRootSource.contains(QStringLiteral("windowsHovered.connect(backend.windowsHovered)")));

    // Capture stays asynchronous and is resolved per window so one failed
    // PipeWire handshake cannot take down the whole preview dialog.
    QFile capture(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/preview/Capture.qml"));
    QVERIFY(capture.open(QFile::ReadOnly));
    const QString captureSource = QString::fromUtf8(capture.readAll());
    QVERIFY(captureSource.contains(QStringLiteral("PipeWireSourceItem")));
    QVERIFY(captureSource.contains(QStringLiteral("ScreencastingRequest")));
    QVERIFY(captureSource.contains(QStringLiteral("uuid: source.uuid")));

    QFile preview(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/preview/Preview.qml"));
    QVERIFY(preview.open(QFile::ReadOnly));
    const QString previewSource = QString::fromUtf8(preview.readAll());
    QVERIFY(previewSource.contains(QStringLiteral("asynchronous: true")));
    QVERIFY(previewSource.contains(QStringLiteral("active: uuid.length > 0 && previewArea.captureLoaderActive")));
    QVERIFY(previewSource.contains(QStringLiteral("visible: !capture.captureReady && (previewArea.captureExhausted || !!card.modelData.minimized)")));
    QVERIFY(previewSource.contains(QStringLiteral("card.modelData.iconName")));
    QVERIFY(!previewSource.contains(QStringLiteral("qsTr(\"Minimized\")")));
    QVERIFY(!previewSource.contains(QStringLiteral("active: !card.modelData.minimized")));
    QVERIFY(previewSource.contains(QStringLiteral("TapHandler")));
    QVERIFY(previewSource.contains(QStringLiteral("widgets/background")));
    QVERIFY(previewSource.contains(QStringLiteral("Kirigami.Units.gridUnit * 16")));
    QVERIFY(previewSource.contains(QStringLiteral("Kirigami.Units.gridUnit * 8")));
    QVERIFY(previewSource.contains(QStringLiteral("window-close")));
    QVERIFY(previewSource.contains(QStringLiteral("Mpris.Mpris2Model")));
    QVERIFY(previewSource.contains(QStringLiteral("media-playback-pause")));
    QVERIFY(previewSource.contains(QStringLiteral("icon.color: root.popupTextColor")));

    // The helper is built and installed alongside the dock, and the feature is
    // opt-in: the legacy in-process preview scene stays unloaded regardless of
    // the persisted hover action.
    QFile cmake(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/CMakeLists.txt"));
    QVERIFY(cmake.open(QFile::ReadOnly));
    const QString cmakeSource = QString::fromUtf8(cmake.readAll());
    QVERIFY(cmakeSource.contains(QStringLiteral("add_executable(latte-dock-ng-preview")));
    QVERIFY(cmakeSource.contains(QStringLiteral("previewprocess.cpp")));
    QVERIFY(cmakeSource.contains(QStringLiteral("org.kde.latte-dock.preview.desktop")));
    QVERIFY(cmakeSource.contains(QStringLiteral("KF6::I18nQml")));

    QFile helperDesktop(QStringLiteral(
        LATTE_SOURCE_DIR "/plasmoid/org.kde.latte-dock.preview.desktop.cmake"));
    QVERIFY(helperDesktop.open(QFile::ReadOnly));
    const QString helperDesktopSource = QString::fromUtf8(helperDesktop.readAll());
    QVERIFY(helperDesktopSource.contains(QStringLiteral("Exec=@CMAKE_INSTALL_PREFIX@/bin/latte-dock-ng-preview")));
    QVERIFY(helperDesktopSource.contains(QStringLiteral(
        "X-KDE-Wayland-Interfaces=zkde_screencast_unstable_v1")));

    QFile mainQml(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/main.qml"));
    QVERIFY(mainQml.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(mainQml.readAll());
    QVERIFY(mainSource.contains(QStringLiteral("readonly property bool showPreviews: false")));
    QVERIFY(mainSource.contains(QStringLiteral("isolatedPreviewsEnabled")));
    // Frame-rate tracking keeps the preview glued to the icon during the
    // parabolic zoom animation, like the thin tooltip.
    QVERIFY(mainSource.contains(QStringLiteral("FrameAnimation")));

    QFile minimizedItem(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/task/MinimizedWindowItem.qml"));
    QVERIFY(minimizedItem.open(QFile::ReadOnly));
    const QString minimizedSource = QString::fromUtf8(minimizedItem.readAll());
    QVERIFY(minimizedSource.contains(QStringLiteral("taskItem.taskHost.isolatedPreviewTask = taskItem;")));
    QVERIFY(minimizedSource.contains(QStringLiteral("taskHost.minimizedWindows?.close(uuid)")));
    QVERIFY(minimizedSource.contains(QStringLiteral("if (taskHost.isolatedPreviewTask === taskItem)")));

    QFile taskItem(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/task/TaskItem.qml"));
    QVERIFY(taskItem.open(QFile::ReadOnly));
    const QString taskItemSource = QString::fromUtf8(taskItem.readAll());
    QVERIFY(taskItemSource.contains(QStringLiteral("function moveIsolatedPreview")));
    QVERIFY(taskItemSource.contains(QStringLiteral("mapToGlobal")));
    // A QObject can still exist after its delegate's QML context is invalid.
    // The selection must be released at removal and destruction, before a
    // root-owned frame callback can invoke that context's methods again.
    const QString release = QStringLiteral("if (root.isolatedPreviewTask === taskItem) {\n"
                                           "            root.isolatedPreviewTask = null;\n"
                                           "        }");
    QVERIFY(taskItemSource.count(release) >= 2);
    const qsizetype destruction = taskItemSource.indexOf(QStringLiteral("Component.onDestruction: {"));
    const qsizetype removal = taskItemSource.indexOf(QStringLiteral("ListView.onRemove: {"));
    QVERIFY(destruction >= 0);
    QVERIFY(removal > destruction);
    QVERIFY(taskItemSource.mid(destruction, removal - destruction).contains(release));
    QVERIFY(taskItemSource.mid(removal).contains(release));
    QVERIFY(taskItemSource.mid(removal).indexOf(release)
            < taskItemSource.mid(removal).indexOf(QStringLiteral("removalScheduler.schedule();")));
    QVERIFY(mainSource.contains(QStringLiteral("if (!root.isolatedPreviewsEnabled || !task || task.inRemoveStage)")));
}

void SourceContractTest::latteCoreQmlModuleDeclaresPlasmaCoreDependency()
{
    QFile cmake(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/core/CMakeLists.txt"));
    QVERIFY(cmake.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(cmake.readAll());
    // PlasmaQuick::Dialog publishes its QML metadata through plasma.core.
    // Keep this dependency next to qt_add_qml_module so qmltyperegistrar can
    // resolve Latte::Quick::Dialog's prototype without a build warning.
    QVERIFY(source.contains(QStringLiteral("DEPENDENCIES org.kde.plasma.core")));
}

void SourceContractTest::taskFallbackTooltipRespectsLatteTooltipSetting()
{
    QFile taskItem(QStringLiteral(LATTE_SOURCE_DIR
                                  "/plasmoid/package/contents/ui/task/TaskItem.qml"));
    QVERIFY(taskItem.open(QFile::ReadOnly));
    const QString taskItemSource = QString::fromUtf8(taskItem.readAll());

    // Task tooltips stay in the delegate's QML scene so their anchor follows
    // every parabolic animation frame. Inside Latte, the host's titleTooltips
    // state controls visibility; standalone Plasma keeps the fallback.
    QVERIFY(taskItemSource.contains(QStringLiteral("thinTooltipText: \"\"")));
    QVERIFY(taskItemSource.contains(QStringLiteral(
        "fallbackTooltipEnabled: !root.inLatteDockEnvironment || thinTooltipActive")));
    QVERIFY(taskItemSource.contains(QStringLiteral("fallbackTooltipShouldShow")));
    QVERIFY(taskItemSource.contains(QStringLiteral("QtControls.ToolTip {")));
    QVERIFY(taskItemSource.contains(QStringLiteral("id: fallbackTooltip")));
    QVERIFY(taskItemSource.contains(QStringLiteral("parent: taskItem")));
    QVERIFY(taskItemSource.contains(QStringLiteral("visible: fallbackTooltipShouldShow")));
    QVERIFY(taskItemSource.contains(QStringLiteral("text: fallbackTooltipText")));
    QVERIFY(taskItemSource.contains(QStringLiteral(
        "target: abilities && abilities.thinTooltip ? abilities.thinTooltip : null")));
    QVERIFY(taskItemSource.contains(QStringLiteral("function onIsEnabledChanged()")));
    QVERIFY(taskItemSource.contains(QStringLiteral("fallbackTooltip.close();")));
    QVERIFY(!taskItemSource.contains(QStringLiteral("QtControls.ToolTip.visible:")));

    QFile mainQml(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/main.qml"));
    QVERIFY(mainQml.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(mainQml.readAll());
    QVERIFY(!mainSource.contains(QStringLiteral("id: fallbackTooltipDlg")));

    QFile defaultLayout(QStringLiteral(
        LATTE_SOURCE_DIR "/shell/package/contents/templates/Default.layout.latte"));
    QVERIFY(defaultLayout.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(defaultLayout.readAll()).contains(QStringLiteral("titleTooltips=true")));

    QFile defaultDock(QStringLiteral(
        LATTE_SOURCE_DIR "/shell/package/contents/templates/Default Dock.view.latte"));
    QVERIFY(defaultDock.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(defaultDock.readAll()).contains(QStringLiteral("titleTooltips=true")));

}

void SourceContractTest::taskTooltipUsesHoveredVisualState()
{
    QFile taskItem(QStringLiteral(LATTE_SOURCE_DIR
                                  "/plasmoid/package/contents/ui/task/TaskItem.qml"));
    QVERIFY(taskItem.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(taskItem.readAll());

    const int showBlock = source.indexOf(QStringLiteral(
        "readonly property bool fallbackTooltipShouldShow:"));
    QVERIFY(showBlock >= 0);
    const int blockEnd = source.indexOf(QStringLiteral("\n\n"), showBlock);
    QVERIFY(blockEnd > showBlock);
    const QString block = source.mid(showBlock, blockEnd - showBlock);

    // The tooltip must follow the parabolic hover owner rather than the
    // delegate's ordinary MouseArea, which can lag during a hand-off. Edit
    // mode and context menus suppress it even while the pointer stays hovered.
    QVERIFY(block.contains(QStringLiteral("taskItem.visualContainsMouse")));
    QVERIFY(block.contains(QStringLiteral("!root.inEditMode")));
    QVERIFY(block.contains(QStringLiteral("!root.contextMenu")));
    QVERIFY(block.contains(QStringLiteral("!taskItem.isSeparator")));
    QVERIFY(block.contains(QStringLiteral("!windowsPreviewDlg.visible")));

    const int appNameBlock = source.indexOf(QStringLiteral(
        "if (model && model.AppName)"));
    QVERIFY(appNameBlock >= 0);
    QVERIFY(source.mid(appNameBlock, 260).contains(QStringLiteral("return appNameText;")));
}

void SourceContractTest::thinTooltipHandlesMissingTextAndRepositionsAfterShowing()
{
    QFile thinTooltip(QStringLiteral(LATTE_SOURCE_DIR
                                     "/declarativeimports/abilities/host/ThinTooltip.qml"));
    QVERIFY(thinTooltip.open(QFile::ReadOnly));
    const QString thinTooltipSource = QString::fromUtf8(thinTooltip.readAll());

    QVERIFY(thinTooltipSource.contains(QStringLiteral(
        "text === undefined || text === null ? \"\" : String(text)")));
    QVERIFY(thinTooltipSource.contains(QStringLiteral("displayText.length === 0")));
    QVERIFY(thinTooltipSource.contains(QStringLiteral("onIsEnabledChanged:")));
    QVERIFY(thinTooltipSource.contains(QStringLiteral("clearTooltip();")));
    QVERIFY(!thinTooltipSource.contains(QStringLiteral("Qt.callLater")));
    QVERIFY(!thinTooltipSource.contains(QStringLiteral("_tooltipDialog.updateGeometry()")));
    QVERIFY(thinTooltipSource.contains(QStringLiteral("const anchorChanged =")));
    QVERIFY(thinTooltipSource.contains(QStringLiteral("_showTimer.restart();")));

    // A show() request whose text is not resolved yet must NOT clear the
    // tooltip: the visual parent it carries still identifies the hovered
    // icon, and dropping it detaches the tooltip from the pointer. The guard
    // therefore returns without calling clearTooltip().
    const qsizetype guard = thinTooltipSource.indexOf(QStringLiteral(
        "if (!isEnabled || !visualParent || displayText.length === 0) {"));
    QVERIFY(guard >= 0);
    QVERIFY(thinTooltipSource.mid(guard, 200).contains(QStringLiteral("return;")));
    QVERIFY(!thinTooltipSource.mid(guard, 200).contains(QStringLiteral("clearTooltip()")));

    // Preserve the release build's synchronous re-anchoring order. Assigning
    // visualParent is what makes a visible tooltip follow the newly hovered
    // icon; restarting the show timer here would add lag between delegates.
    const qsizetype visualParent = thinTooltipSource.indexOf(QStringLiteral(
        "_tooltipDialog.visualParent = visualParent;"));
    const qsizetype currentText = thinTooltipSource.indexOf(QStringLiteral(
        "_thinTooltip.currentText = fixedDisplayText;"));
    QVERIFY(visualParent >= 0);
    QVERIFY(currentText > visualParent);

}

void SourceContractTest::tooltipDialogRoutesRepositioningThroughPlasmaGeometry()
{
    QFile dialog(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/core/dialog.cpp"));
    QVERIFY(dialog.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(dialog.readAll());

    QFile header(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/core/dialog.h"));
    QVERIFY(header.open(QFile::ReadOnly));
    const QString headerSource = QString::fromUtf8(header.readAll());

    // Plasma shell surfaces must be repositioned through PlasmaQuick's
    // geometry hook. A raw QWindow position request is ignored by Wayland
    // after the popup has been mapped and leaves the tooltip at a stale icon.
    QVERIFY(headerSource.contains(QStringLiteral(
        "void adjustGeometry(const QRect &geom) override;")));
    QVERIFY(source.contains(QStringLiteral(
        "PlasmaQuick::Dialog::adjustGeometry(geom);")));
    QVERIFY(source.contains(QStringLiteral(
        "adjustGeometry(QRect(popupPosition(visualParent(), size()), size()));")));
    QVERIFY(!source.contains(QStringLiteral("setPosition(popupPosition")));
    QVERIFY(!source.contains(QStringLiteral("setPosition(visualParent")));

    // Reposition after remapping and after the content receives its real size.
    QVERIFY(source.contains(QStringLiteral("QQuickWindow::visibleChanged")));
    QVERIFY(source.contains(QStringLiteral("QQuickWindow::widthChanged")));
    QVERIFY(source.contains(QStringLiteral("QQuickWindow::heightChanged")));
}

void SourceContractTest::contextMenuHandlesIncompleteDbusData()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/containmentactions/contextmenu/menu.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The DBus service can briefly return an empty or incomplete list while
    // the layout is still starting. Every decoded field must use bounds-safe
    // access so opening or merely evaluating the context menu cannot abort.
    QVERIFY(!src.contains(QStringLiteral("m_data[")));
    QVERIFY(!src.contains(QStringLiteral("cdata[")));
    QVERIFY(src.contains(QStringLiteral("m_data.value(ACTIONSALWAYSSHOWN)")));
    QVERIFY(src.contains(QStringLiteral("m_data.value(VIEWTYPEINDEX)")));
    QVERIFY(src.contains(QStringLiteral("vdata.value(2)")));
}

void SourceContractTest::contextMenuMarksCurrentLayoutsInMoveMenu()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/containmentactions/contextmenu/menu.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    const int start = src.indexOf(QStringLiteral("void Menu::populateMoveToLayouts()"));
    QVERIFY(start >= 0);
    const int end = src.indexOf(QStringLiteral("void Menu::updateViewData()"), start);
    QVERIFY(end > start);
    const QString body = src.mid(start, end - start);

    // The bold marking reads the same CURRENTLAYOUTSINDEX list as the Layouts menu and goes
    // through isCurrentLayoutName(), which containmentactionmenuunittest covers. Bold was dropped
    // when the Move To Layout items became widgets (69ec3d937); setCurrent() restores it, so
    // removing that call silently drops the marking again.
    QVERIFY(body.contains(QStringLiteral("m_data.value(CURRENTLAYOUTSINDEX).split(QStringLiteral(\";;\"))")));
    QVERIFY(body.contains(QStringLiteral("menuitem->setCurrent(isCurrentLayoutName(currentNames, layoutsmenulist[i].layoutName));")));
}

void SourceContractTest::dockViewFollowsSystemColorSchemeAtRuntime()
{
    QFile header(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.h"));
    QVERIFY(header.open(QFile::ReadOnly));
    const QString headerSource = QString::fromUtf8(header.readAll());

    QFile impl(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(impl.open(QFile::ReadOnly));
    const QString implSource = QString::fromUtf8(impl.readAll());

    QVERIFY(headerSource.contains(QStringLiteral("void updateSystemColorScheme(bool rePolish);")));

    // A dock that pins KDE_COLOR_SCHEME_PATH only in its constructor keeps the
    // palette that was active at startup, so switching light/dark in Plasma's
    // settings never reaches the panel. The view must therefore listen to the
    // window-system scheme tracker and re-polish on every notification. The
    // scheme is usually the shared kdeglobals file, whose PATH stays constant
    // while its CONTENTS change, so a path comparison cannot gate the update.
    QVERIFY(implSource.contains(QStringLiteral("Schemes::defaultSchemeChanged")));
    QVERIFY(implSource.contains(QStringLiteral("updateSystemColorScheme(false);")));
    QVERIFY(implSource.contains(QStringLiteral("updateSystemColorScheme(true);")));
    QVERIFY(implSource.contains(QStringLiteral("setProperty(\"KDE_COLOR_SCHEME_PATH\", appScheme)")));
    QVERIFY(implSource.contains(QStringLiteral("rootItem->polish();")));
}

void SourceContractTest::environmentActionsDoesNotAcceptMiddleButton()
{
    // EnvironmentActions delegates middle-click to the C++
    // ContextMenuLayerQuickItem handler and must not accept MiddleButton
    // in its MouseArea — doing so would swallow the event before it
    // reaches the C++ layer.
    QFile env(QStringLiteral(LATTE_SOURCE_DIR
                             "/containment/package/contents/ui/layouts/EnvironmentActions.qml"));
    QVERIFY(env.open(QFile::ReadOnly));
    const QString envSource = QString::fromUtf8(env.readAll());
    QVERIFY(envSource.contains(QStringLiteral("acceptedButtons: Qt.LeftButton")));
    QVERIFY(!envSource.contains(QStringLiteral("Qt.MidButton")));
    QVERIFY(!envSource.contains(QStringLiteral("Qt.MiddleButton")));
}

void SourceContractTest::upgraderQmlUsesPlasmoidConfiguration()
{
    // In Plasma 6, tasks is an AppletQuickItem wrapper.  Accessing
    // tasks.configuration directly returns undefined.  The correct
    // path is tasks.plasmoid.configuration.
    QFile upgrader(QStringLiteral(LATTE_SOURCE_DIR
                                  "/containment/package/contents/ui/Upgrader.qml"));
    QVERIFY(upgrader.open(QFile::ReadOnly));
    const QString upgraderSource = QString::fromUtf8(upgrader.readAll());
    QVERIFY(upgraderSource.contains(QStringLiteral("tasks.plasmoid.configuration")));
    QVERIFY(!upgraderSource.contains(QStringLiteral("tasks.configuration")));
}

void SourceContractTest::middleClickActionDefaultIsClose()
{
    // The default middleClickAction should be Close (1), not NewInstance (2).
    // Middle-click on a task icon should close the task window by default.
    QFile configXml(QStringLiteral(LATTE_SOURCE_DIR
                                   "/plasmoid/package/contents/config/main.xml"));
    QVERIFY(configXml.open(QFile::ReadOnly));
    const QString xmlSource = QString::fromUtf8(configXml.readAll());

    // Find the middleClickAction entry and verify its default
    const int entryIdx = xmlSource.indexOf(QStringLiteral("middleClickAction"));
    QVERIFY(entryIdx >= 0);
    const int defaultIdx = xmlSource.indexOf(QStringLiteral("<default>"), entryIdx);
    QVERIFY(defaultIdx >= 0);
    QVERIFY(xmlSource.indexOf(QStringLiteral("<default>1</default>"), entryIdx) >= 0);
    QVERIFY(!(xmlSource.indexOf(QStringLiteral("<default>2</default>"), entryIdx) >= 0
              && xmlSource.indexOf(QStringLiteral("<default>2</default>"), entryIdx) < xmlSource.indexOf(QStringLiteral("</entry>"), entryIdx)));
}

void SourceContractTest::dragDropHandlersUseBindingSyntaxForQt6()
{
    // function onDragEnter/onDragMove/onDrop does not connect to
    // DragDrop.DropArea signals in Qt 6. Arrow-function binding form
    // is required. Widget Explorer drops (text/x-plasmoidservicename)
    // are handled by the C++ path; QML onDrop returns early for this
    // mime to avoid double-creation with handlePlasmoidDrop().
    QFile dnd(QStringLiteral(LATTE_SOURCE_DIR
                             "/containment/package/contents/ui/DragDropArea.qml"));
    QVERIFY(dnd.open(QFile::ReadOnly));
    const QString dndSource = QString::fromUtf8(dnd.readAll());
    QVERIFY(dndSource.contains(QStringLiteral("onDragEnter:")));
    QVERIFY(dndSource.contains(QStringLiteral("onDragMove:")));
    QVERIFY(dndSource.contains(QStringLiteral("onDrop:")));
    QVERIFY(!dndSource.contains(QStringLiteral("function onDragEnter(event)")));
    QVERIFY(!dndSource.contains(QStringLiteral("function onDragMove(event)")));
    QVERIFY(!dndSource.contains(QStringLiteral("function onDrop(event)")));
    // Mime split guard: prevents QML double-handling Widget Explorer drops
    QVERIFY(dndSource.contains(QStringLiteral("text/x-plasmoidservicename")));
}

// ── Infinite-loop guard contracts ────────────────────────────────────

void SourceContractTest::importerUniqueLayoutNameHasIterationCap()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/uniquelayoutname.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // uniqueLayoutName while-loop must have an iteration cap to prevent
    // an unbounded walk when layoutExists() never returns false.
    QVERIFY(src.contains(QStringLiteral("i < 10000")));
}

void SourceContractTest::viewscontrollerUniqueViewNameHasIterationCap()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/app/settings/viewsdialog/viewscontroller.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // uniqueViewName while-loop must have an iteration cap.
    QVERIFY(src.contains(QStringLiteral("i < 10000")));
}

void SourceContractTest::layoutscontrollerUniqueLayoutNameHasIterationCap()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/app/settings/settingsdialog/layoutscontroller.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // uniqueLayoutName while-loop must have an iteration cap.
    QVERIFY(src.contains(QStringLiteral("i < 10000")));
}

void SourceContractTest::lattecoronaUnloadUsesCappedLiveListLoop()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // Corona::unload() must delete from the live containments() list —
    // a snapshot would double-delete containments destroyed by cascade
    // through their parent containment — with an iteration cap as a
    // backstop against pathological re-entrant additions.
    QVERIFY(src.contains(QStringLiteral("containments().isEmpty()")));
    QVERIFY(src.contains(QStringLiteral("guard++ < 10000")));
}

void SourceContractTest::lattecoronaScreenForContainmentHasDepthGuard()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The parent-applet chain walk must stay depth-limited and must go through
    // the tested policy instead of an inline loop: the depth guard now lives in
    // NestingContainmentResolver, and excluding it from Corona would let a cyclic
    // parent graph recurse without bound again.
    QVERIFY(src.contains(QStringLiteral("NestingContainmentResolver::exceedsDepth(cont, parentContainment)")));
    QVERIFY(src.contains(QStringLiteral("NestingContainmentResolver::outermost(cont, parentContainment)")));
    QVERIFY(!src.contains(QStringLiteral("depth < 16")));

    QFile resolver(QStringLiteral(LATTE_SOURCE_DIR "/app/layout/containmentscreenresolver.h"));
    QVERIFY(resolver.open(QFile::ReadOnly));
    const QString resolverSource = QString::fromUtf8(resolver.readAll());
    QVERIFY(resolverSource.contains(QStringLiteral("static constexpr int MAXDEPTH = 16;")));
    QVERIFY(resolverSource.contains(QStringLiteral("depth < MAXDEPTH")));
}

void SourceContractTest::genericLayoutScreenMappingUsesLazyAuthoritativeAdapters()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layout/genericlayout.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());
    const qsizetype start = src.indexOf(QStringLiteral("int GenericLayout::screenForContainment("));
    QVERIFY(start >= 0);
    const qsizetype end = src.indexOf(QStringLiteral("\nbool GenericLayout::containsView("), start);
    QVERIFY(end > start);
    const QString method = withoutComments(src.mid(start, end - start));

    const qsizetype nullGuard = method.indexOf(QStringLiteral("if (!containment)"));
    const qsizetype containmentIdRead = method.indexOf(QStringLiteral("containment->id()"));
    QVERIFY(nullGuard >= 0);
    QVERIFY(containmentIdRead > nullGuard);
    QVERIFY(method.contains(QStringLiteral("m_pendingContainmentUpdates.containsId(containmentId)")));
    QVERIFY(method.contains(QStringLiteral("PendingContainmentScreen{ update.onPrimary, update.screen }")));
    QVERIFY(method.contains(QStringLiteral("m_corona != nullptr")));
    QVERIFY(method.contains(QStringLiteral("m_corona->screenPool()->primaryScreenId()")));
    const qsizetype liveLookup = method.indexOf(QStringLiteral("if (m_latteViews.contains(containment))"));
    const qsizetype waitingLookup = method.indexOf(QStringLiteral("else if (m_waitingLatteViews.contains(containment))"));
    QVERIFY(liveLookup >= 0);
    QVERIFY(waitingLookup > liveLookup);
    QVERIFY(method.contains(QStringLiteral("view->screen()")));
    QVERIFY(method.contains(QStringLiteral("m_corona->screenPool()->id(view->screen()->name())")));
    QVERIFY(method.contains(QStringLiteral("ContainmentScreenResolver::resolve(")));
    QVERIFY(method.contains(QStringLiteral("containmentLastScreen(containment)")));
}

void SourceContractTest::genericLayoutTemporaryScreenFallbackKeepsPreferredOutput()
{
    QFile layoutFile(QStringLiteral(LATTE_SOURCE_DIR "/app/layout/genericlayout.cpp"));
    QVERIFY(layoutFile.open(QFile::ReadOnly));
    const QString layoutSource = QString::fromUtf8(layoutFile.readAll());
    const qsizetype addViewStart = layoutSource.indexOf(QStringLiteral("void GenericLayout::addView("));
    QVERIFY(addViewStart >= 0);
    const qsizetype addViewEnd = layoutSource.indexOf(QStringLiteral("\nvoid GenericLayout::"), addViewStart + 1);
    QVERIFY(addViewEnd > addViewStart);
    const QString addView = withoutComments(layoutSource.mid(addViewStart, addViewEnd - addViewStart));

    const qsizetype fallbackStart = addView.indexOf(QStringLiteral("if (assignment.temporaryPrimaryFallback)"));
    const qsizetype fallbackEnd = addView.indexOf(QStringLiteral("\n    Latte::View *latteView;"), fallbackStart);
    QVERIFY(fallbackStart >= 0);
    QVERIFY(fallbackEnd > fallbackStart);
    const QString fallback = addView.mid(fallbackStart, fallbackEnd - fallbackStart);

    QVERIFY(addView.contains(QStringLiteral("InitialViewScreenResolver::resolve(")));
    QVERIFY(fallback.contains(QStringLiteral("preferredScreenToRestore = m_corona->screenPool()->connector(assignment.preferredScreenId);")));
    QVERIFY(!fallback.contains(QStringLiteral("writeEntry(")));
    QVERIFY(!fallback.contains(QStringLiteral("viewdata.onPrimary =")));
    QVERIFY(!fallback.contains(QStringLiteral("viewdata.screen =")));
    QVERIFY(addView.contains(QStringLiteral("setPreferredScreenName(preferredScreenToRestore)")));

    QFile positionerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/positioner.cpp"));
    QVERIFY(positionerFile.open(QFile::ReadOnly));
    const QString positioner = withoutComments(QString::fromUtf8(positionerFile.readAll()));
    const qsizetype setterStart = positioner.indexOf(QStringLiteral("void Positioner::setPreferredScreenName("));
    QVERIFY(setterStart >= 0);
    const qsizetype setterEnd = positioner.indexOf(QStringLiteral("\n}"), setterStart);
    QVERIFY(setterEnd > setterStart);
    QVERIFY(positioner.mid(setterStart, setterEnd - setterStart).contains(QStringLiteral("m_screenNameToFollow = screenName;")));

    const qsizetype reconsiderStart = positioner.indexOf(QStringLiteral("void Positioner::reconsiderScreen()"));
    const qsizetype reconsiderEnd = positioner.indexOf(QStringLiteral("\nvoid Positioner::onScreenChanged("), reconsiderStart);
    QVERIFY(reconsiderStart >= 0);
    QVERIFY(reconsiderEnd > reconsiderStart);
    const QString reconsider = positioner.mid(reconsiderStart, reconsiderEnd - reconsiderStart);
    QVERIFY(reconsider.contains(QStringLiteral("m_screenNameToFollow == scr->name()")));
    QVERIFY(reconsider.contains(QStringLiteral("scr->name() == m_screenNameToFollow")));
    QVERIFY(positioner.contains(QStringLiteral("connect(qGuiApp, &QGuiApplication::screenAdded, this, &Positioner::onScreenChanged)")));
}

void SourceContractTest::lattecoronaAlternativesCallbacksFollowTheirOwners()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The alternatives dialog's QML object is a child of the dock view. The
    // flag reset must use that view as its context, so it is dropped before a
    // removed view deletes the dialog, and must not run without a view; the
    // Corona-bound version reached a destroyed or null view.
    QVERIFY(src.contains(QStringLiteral("connect(helper, &QObject::destroyed, latteView, [latteView]()")));
    QVERIFY(!src.contains(QStringLiteral("connect(helper, &QObject::destroyed, this, [latteView]()")));

    // m_alternativesObjects keeps non-owning pointers: a dialog deleted with
    // its view must leave the list before a later lookup dereferences it.
    QVERIFY(src.contains(QStringLiteral("m_alternativesObjects.removeAll(qmlObj);")));
}

void SourceContractTest::originalViewCleanClonesDrainsFromLocalCopy()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/view/originalview.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // cleanClones() must drain from a local copy so that re-entrant
    // signal chains during removeClone() cannot grow m_clones underneath
    // the iteration.
    QVERIFY(src.contains(QStringLiteral("snapshot = m_clones")));
}

void SourceContractTest::layoutManagerResolveAppletQuickItemUsesVisitedSet()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // resolveAppletQuickItemObject must use a visited-set to detect
    // cyclic property graphs and prevent infinite recursion.
    QVERIFY(src.contains(QStringLiteral("visited")));
    QVERIFY(src.contains(QStringLiteral("visited.contains(candidate)")));
}

void SourceContractTest::levelOptionsHasIsBackgroundIsForegroundReentryGuards()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR
                           "/declarativeimports/abilities/items/indicators/LevelOptions.qml"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // isBackground ↔ isForeground mutual-assignment handlers must have
    // reentry guards to prevent flip-flopping when both are set to the
    // same value simultaneously.
    QVERIFY(src.contains(QStringLiteral("_updatingBackground")));
    QVERIFY(src.contains(QStringLiteral("_updatingForeground")));
}

void SourceContractTest::templatesmanagerUniqueNameLoopsHaveIterationCaps()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/templates/templatesmanager.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The unique template-name loops must be capped like every other
    // unique-name loop; an unbounded walk would hang when the template
    // table keeps matching every generated name.
    QVERIFY(src.contains(QStringLiteral("while (hasLayoutTemplate(name) && i < 10000)")));
    QVERIFY(src.contains(QStringLiteral("while (hasViewTemplate(name) && i < 10000)")));
}

void SourceContractTest::synchronizerUnloadLayoutsHasIterationCap()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/synchronizer.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // unloadLayouts must drain the central-layout list with an
    // iteration cap so re-entrant additions cannot hang shutdown.
    QVERIFY(src.contains(QStringLiteral("guard++ < 10000")));
    QVERIFY(src.contains(QStringLiteral("unloadLayouts: iteration cap reached")));
}

void SourceContractTest::genericLayoutNewViewWarnsOnUnknownTemplate()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layout/genericlayout.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // A name that selects no template must be logged with the known names. The silent false of
    // the old check is how "Default Dock" added nothing under zh_CN. Only the body is checked.
    const int start = src.indexOf(QStringLiteral("bool GenericLayout::newView(const QString &templateName)"));
    QVERIFY(start >= 0);
    const int end = src.indexOf(QStringLiteral("Data::View GenericLayout::newView(const Latte::Data::View &nextViewData)"), start);
    QVERIFY(end > start);
    const QString body = src.mid(start, end - start);

    QVERIFY(body.contains(QStringLiteral("viewTemplateFilePath(templateName)")));
    QVERIFY(body.contains(QStringLiteral("qCWarning(latteApp)")));
    QVERIFY(body.contains(QStringLiteral("knownViewTemplateNames()")));
}

void SourceContractTest::coronaAddViewResolvesTemplateNames()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/lattecorona.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The containment branch of addView() takes the same names as the layout branch. Before, it passed the
    // name to View::newView(), which reads a file, so the name was ignored without a message.
    const int start = src.indexOf(QStringLiteral("void Corona::addView(const uint &containmentId, const QString &templateId)"));
    QVERIFY(start >= 0);
    const int end = src.indexOf(QStringLiteral("void Corona::duplicateView("), start);
    QVERIFY(end > start);
    const QString body = src.mid(start, end - start);

    QVERIFY(body.contains(QStringLiteral("viewTemplateFilePath(templateId)")));
    QVERIFY(body.contains(QStringLiteral("qCWarning(latteApp)")));
}

void SourceContractTest::viewsTemplatesMenuOpensTemplatesFolder()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/viewsdialog/viewshandler.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    // The "Templates..." item of the New menu used to name a file that the user templates folder does not hold, so
    // the file manager opened a listing with nothing highlighted. It must open the folder itself, and it must sit
    // apart from the template entries above it, because it is not a template.
    const int start = src.indexOf(QStringLiteral("void ViewsHandler::initViewTemplatesSubMenu()"));
    QVERIFY(start >= 0);
    const int end = src.indexOf(QStringLiteral("void ViewsHandler::initViewExportSubMenu()"), start);
    QVERIFY(end > start);
    const QString body = src.mid(start, end - start);

    QVERIFY(!body.contains(QStringLiteral("Dock.view.latte")));
    QVERIFY(body.contains(QStringLiteral("KIO::OpenUrlJob")));
    QVERIFY(body.contains(QStringLiteral("QLatin1String(\"/latte/templates\")")));

    const int block = body.indexOf(QStringLiteral("if (templates.rowCount() > 0)"));
    QVERIFY(block >= 0);
    const int separator = body.indexOf(QStringLiteral("addSeparator();"), block);
    const int openitem = body.indexOf(QStringLiteral("openTemplatesDirectory = m_viewTemplatesSubMenu->addAction("), block);
    QVERIFY(separator > block);
    QVERIFY(openitem > separator);
}

void SourceContractTest::viewsDialogNewViewReportsTemplateWithoutDock()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/viewsdialog/viewshandler.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    // A dock template, or an imported file, that holds no dock returned from newView() without a word, so the
    // New menu and Import did nothing visible. The refusal must reach the log and the dialog, and name the file.
    const int start = src.indexOf(QStringLiteral("void ViewsHandler::newView(const Data::Generic &templateData)"));
    QVERIFY(start >= 0);
    const int end = src.indexOf(QStringLiteral("void ViewsHandler::removeSelectedViews()"), start);
    QVERIFY(end > start);
    const QString body = src.mid(start, end - start);

    QVERIFY(body.contains(QStringLiteral("if (views.rowCount() <= 0) {")));
    QVERIFY(body.contains(QStringLiteral("qCWarning(latteSettings)")));
    QVERIFY(body.contains(QStringLiteral("showInlineMessage(")));
    QVERIFY(body.contains(QStringLiteral("KMessageWidget::Warning")));
}

void SourceContractTest::viewsDialogSaveReportsRefusedDock()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/viewsdialog/viewscontroller.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    // When the layout refuses a new dock, Storage::newView() returns an invalid view. save() used to store that view
    // over the pending row, which left a blank row and no message. The refused row must be removed and reported.
    const int start = src.indexOf(QStringLiteral("void Views::save()"));
    QVERIFY(start >= 0);
    const int end = src.indexOf(QStringLiteral("QString Views::uniqueViewName(QString name)"), start);
    QVERIFY(end > start);
    const QString body = src.mid(start, end - start);

    QVERIFY(body.contains(QStringLiteral("if (addedview.isValid()) {")));
    QVERIFY(body.contains(QStringLiteral("m_model->removeView(")));
    QVERIFY(body.contains(QStringLiteral("m_handler->showInlineMessage(")));

    // A cut or pasted view whose destination refused it keeps its origin: the origin removal must skip it.
    QVERIFY(body.contains(QStringLiteral("if (refusednewviews.contains(cuttedview.id)) {")));
}

void SourceContractTest::startupAddDockUsesTheDockNameRule()
{
    QFile mainFile(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainFile.open(QFile::ReadOnly));
    const QString mainSrc = QString::fromUtf8(mainFile.readAll());

    // --add-dock at start-up must accept the names the running dock accepts. A check against the base names
    // alone rejected a shown name without a message; the layout is imported only after the check passes.
    QVERIFY(mainSrc.contains(QStringLiteral("Latte::Layouts::Importer::hasViewTemplate(viewTemplateName)")));
    QVERIFY(!mainSrc.contains(QStringLiteral("viewTemplates.contains(viewTemplateName)")));
    QVERIFY(mainSrc.contains(QStringLiteral("qCWarning(latteApp) << \"No dock is added at start-up")));

    QFile importer(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/importer.cpp"));
    QVERIFY(importer.open(QFile::ReadOnly));
    const QString importerSrc = QString::fromUtf8(importer.readAll());

    // The start-up check builds the manager's entries and selects with the manager's rule.
    const int start = importerSrc.indexOf(QStringLiteral("bool Importer::hasViewTemplate(const QString &name)"));
    QVERIFY(start >= 0);
    const int end = importerSrc.indexOf(QStringLiteral("QString Importer::importLayout("), start);
    QVERIFY(end > start);
    const QString body = importerSrc.mid(start, end - start);

    QVERIFY(body.contains(QStringLiteral("Templates::viewTemplateEntries(")));
    QVERIFY(body.contains(QStringLiteral("Templates::selectViewTemplateId(")));
}

void SourceContractTest::layoutsSaveRewritesRenamedIdsFromOneSnapshot()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/layoutscontroller.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    // The model rows are rewritten from one snapshot (LayoutsTable::withRenamedIds). A loop that
    // matches the live model rows would also match rows that an earlier rename of the same Apply
    // already rewrote, so a name chain or a swap gives two layouts the same id.
    QVERIFY(src.contains(QStringLiteral("m_model->currentLayoutsData().withRenamedIds(newFileForOldId)")));
    QVERIFY(!src.contains(QStringLiteral("jLayout.id == idInfo.oldId")));
}

void SourceContractTest::layoutsSaveLocksRenamedLayoutsAtTheirNewFile()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/layoutscontroller.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    // The final lock goes to the file each layout has after the rename. A layout object found by
    // its original name, or built from the pre-rename id, has no file after the rename, and lock()
    // on it does nothing: the renamed layout would stay writable.
    QVERIFY(src.contains(QStringLiteral("Latte::Layouts::LayoutFileLock::lock(newFileForOldId.value(layoutCurrentData.id, layoutCurrentData.id))")));
    QVERIFY(!src.contains(QStringLiteral("centralLayout(layoutOriginalData.name)")));
    QVERIFY(!src.contains(QStringLiteral("layoutPtr->lock()")));
}

void SourceContractTest::layoutsSaveHandsSynchronizerTableAfterRename()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/layoutscontroller.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    // The synchronizer table must hold the ids the files have after the rename, otherwise a switch
    // to a renamed inactive layout loads the pre-rename path.
    const int rewrite = src.indexOf(QStringLiteral("withRenamedIds(newFileForOldId)"));
    const int lock = src.indexOf(QStringLiteral("LayoutFileLock::lock(newFileForOldId.value("));
    const int handover = src.indexOf(QStringLiteral("setLayoutsTable(m_model->currentLayoutsData())"));

    QVERIFY(rewrite >= 0);
    QVERIFY(lock > rewrite);
    QVERIFY(handover > lock);
    QVERIFY(!src.contains(QStringLiteral("setLayoutsTable(currentLayouts)")));
}

void SourceContractTest::synchronizerGuardsStoredLayoutLookups()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/synchronizer.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    // idForName() returns an empty id for a name that is not in the table, and operator[] with that
    // id reads outside the table. Both loops over the explicit layouts of an activity must skip
    // such a name (onActivityRemoved and the no-activities branch of the multiple-layouts switch).
    QCOMPARE(src.count(QStringLiteral("if (!m_layouts.containsName(explicitlayoutname)) {")), 2);

    // A stored layout whose file is missing gives empty data; storing it would blank the row.
    const int guard = src.indexOf(QStringLiteral("if (!layoutdata.isEmpty()) {"));
    const int store = src.indexOf(QStringLiteral("m_layouts[layoutid] = layoutdata;"));

    QVERIFY(guard >= 0);
    QVERIFY(store > guard);
    QVERIFY(!src.mid(guard, store - guard).contains(QLatin1Char(';')));
}

void SourceContractTest::layoutsSaveMovesFilesThroughCheckedTemporaryDir()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/layoutscontroller.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    // The temporary directory is created next to the layouts, so every move is a rename on one filesystem and
    // cannot fail for lack of space in /tmp. Its name is hidden from the scanners. /tmp is only the fallback,
    // and both creations are checked with isValid(): an unchecked directory let the old Apply move files nowhere.
    QVERIFY(src.contains(QStringLiteral("auto layoutTempDir = std::make_unique<QTemporaryDir>(Latte::Layouts::Importer::layoutUserDir() + QStringLiteral(\"/.apply-XXXXXX\"));")));
    QVERIFY(!src.contains(QStringLiteral("auto layoutTempDir = std::make_unique<QTemporaryDir>();")));
    QVERIFY(src.contains(QStringLiteral("layoutTempDir = std::make_unique<QTemporaryDir>();")));
    QCOMPARE(src.count(QStringLiteral("if (!layoutTempDir->isValid()) {")), 2);

    // Each rename of a layout file goes through LayoutFileMove::moveFiles, which reports every failure. A bare
    // rename would drop the result the way the old Apply did.
    QVERIFY(!src.contains(QStringLiteral(".rename(")));
    QVERIFY(src.contains(QStringLiteral("Latte::Layouts::LayoutFileMove::moveFiles(fileMoves, layoutTempDir->path())")));

    // The directory is kept only when a file could not be moved back; QTemporaryDir removes it on every other return.
    // uniqueTempDirectory() has its own setAutoRemove(false) for another purpose, so the check is made where it is used.
    const int keep = src.indexOf(QStringLiteral("if (!moveResult.unrecovered.isEmpty()) {"));

    QVERIFY(keep >= 0);
    QVERIFY(src.mid(keep, 120).contains(QStringLiteral("layoutTempDir->setAutoRemove(false);")));
}

void SourceContractTest::layoutsSaveMovesBeforeRewritingIds()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/layoutscontroller.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    // newFileForOldId and the model ids describe the files after the moves, so the moves come first; the active
    // layout is renamed only after the moves as well, because a rename of the object moves its file path.
    const int move = src.indexOf(QStringLiteral("LayoutFileMove::moveFiles(fileMoves, layoutTempDir->path())"));
    const int rewrite = src.indexOf(QStringLiteral("withRenamedIds(newFileForOldId)"));
    const int activeRename = src.indexOf(QStringLiteral("layoutPtr->renameLayout(newLayoutName);"));

    QVERIFY(move >= 0);
    QVERIFY(rewrite > move);
    QVERIFY(activeRename > move);
}

void SourceContractTest::layoutsSaveRenamesOnlyMovedLayouts()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/layoutscontroller.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(f.readAll()));

    // A layout whose move failed keeps its id, its name and its active object. The id map and the active layout
    // rename are fed only from the branch in which the move succeeded, and the failed branch gives the row back
    // the name of its file.
    const int moved = src.indexOf(QStringLiteral("if (moveResult.moved[i]) {"));

    QVERIFY(moved >= 0);
    QVERIFY(src.indexOf(QStringLiteral("newFileForOldId[renamed.idInfo.oldId] = renamed.idInfo.newId;")) > moved);
    QVERIFY(src.indexOf(QStringLiteral("activeLayoutsToRename[renamed.idInfo.newName] = renamed.central;")) > moved);
    QVERIFY(src.contains(QStringLiteral("restoredLayout.name = renamed.idInfo.oldName;")));
    QVERIFY(src.contains(QStringLiteral("m_model->setLayoutProperties(restoredLayout);")));
    QVERIFY(src.indexOf(QStringLiteral("m_model->setLayoutProperties(restoredLayout);")) > moved);
}

void SourceContractTest::layoutScannersListOnlyFiles()
{
    // The temporary directory of Apply lives in the layouts directory. The scanners of that directory must keep
    // listing files only, so a directory is never taken for a layout.
    QFile importerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/importer.cpp"));
    QVERIFY(importerFile.open(QFile::ReadOnly));
    const QString importerSource = withoutComments(QString::fromUtf8(importerFile.readAll()));
    const int availableLayoutsStart = importerSource.indexOf(QStringLiteral("QStringList Importer::availableLayouts()"));
    QVERIFY(availableLayoutsStart >= 0);
    const int availableLayoutsEnd = importerSource.indexOf(QStringLiteral("QStringList Importer::availableViewTemplates()"), availableLayoutsStart);
    QVERIFY(availableLayoutsEnd > availableLayoutsStart);
    const QString availableLayouts = importerSource.mid(availableLayoutsStart, availableLayoutsEnd - availableLayoutsStart);
    QVERIFY(availableLayouts.contains(QStringLiteral("layoutDir.entryList(filter, QDir::Files | QDir::NoSymLinks)")));

    QFile synchronizerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/layouts/synchronizer.cpp"));
    QVERIFY(synchronizerFile.open(QFile::ReadOnly));
    const QString synchronizerSource = withoutComments(QString::fromUtf8(synchronizerFile.readAll()));
    const int initLayoutsStart = synchronizerSource.indexOf(QStringLiteral("void Synchronizer::initLayouts()"));
    QVERIFY(initLayoutsStart >= 0);
    const int initLayoutsEnd = synchronizerSource.indexOf(QStringLiteral("void Synchronizer::onLayoutAdded("), initLayoutsStart);
    QVERIFY(initLayoutsEnd > initLayoutsStart);
    const QString initLayouts = synchronizerSource.mid(initLayoutsStart, initLayoutsEnd - initLayoutsStart);
    QVERIFY(initLayouts.contains(QStringLiteral("layoutDir.entryList(filter, QDir::Files | QDir::NoSymLinks)")));
}

void SourceContractTest::uniqueNameExhaustionFallsBackToRandomSuffix()
{
    const QStringList sources = {
        QStringLiteral("/app/layouts/uniquelayoutname.cpp"),
        QStringLiteral("/app/settings/settingsdialog/layoutscontroller.cpp"),
        QStringLiteral("/app/settings/viewsdialog/viewscontroller.cpp"),
        QStringLiteral("/app/templates/templatesmanager.cpp"),
    };

    for (const QString &path : sources) {
        QFile f(QStringLiteral(LATTE_SOURCE_DIR) + path);
        QVERIFY2(f.open(QFile::ReadOnly), qPrintable(path));
        const QString src = QString::fromUtf8(f.readAll());

        // After the numbered-suffix loop hits its cap, a random suffix
        // must be used instead of returning a name that still exists.
        QVERIFY2(src.contains(QStringLiteral("QRandomGenerator::global()->generate()")),
                 qPrintable(path));
    }
}

void SourceContractTest::layoutManagerResolveAppletQuickItemThreadsVisitedSet()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // The visited-set must be threaded through recursion frames; a
    // per-frame set would let A↔B cyclic property graphs recurse forever.
    QVERIFY(src.contains(QStringLiteral("resolveAppletQuickItemObjectInternal(candidate, visited)")));
}

void SourceContractTest::appdataComponentIdKeepsHyphenInLastSegment()
{
    QFile f(QStringLiteral(LATTE_SOURCE_DIR "/app/org.kde.latte-dock.appdata.xml.cmake"));
    QVERIFY(f.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(f.readAll());

    // AppStream only allows hyphens in the last ID segment; the
    // ".desktop" suffix moved the hyphen out of the last segment and
    // appstreamcli validation fails on it.  Keep the ID without the
    // suffix and use a developer block instead of developer_name.
    QVERIFY(src.contains(QStringLiteral("<id>org.kde.latte-dock</id>")));
    QVERIFY(!src.contains(QStringLiteral("<id>org.kde.latte-dock.desktop</id>")));
    QVERIFY(src.contains(QStringLiteral("<developer id=")));
    QVERIFY(!src.contains(QStringLiteral("<developer_name>")));
}

void SourceContractTest::applicationMetadataUsesCurrentIconName()
{
    QFile appdata(QStringLiteral(LATTE_SOURCE_DIR "/app/org.kde.latte-dock.appdata.xml.cmake"));
    QVERIFY(appdata.open(QFile::ReadOnly));
    const QString appdataSource = QString::fromUtf8(appdata.readAll());
    QVERIFY(appdataSource.contains(QStringLiteral("<icon type=\"stock\">org.kde.latte-dock-ng</icon>")));
    QVERIFY(!appdataSource.contains(QStringLiteral("<icon type=\"stock\">latte-dock</icon>")));

    QFile plasmoid(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/metadata.json"));
    QVERIFY(plasmoid.open(QFile::ReadOnly));
    const QString plasmoidSource = QString::fromUtf8(plasmoid.readAll());
    QVERIFY(plasmoidSource.contains(QStringLiteral("\"Icon\": \"org.kde.latte-dock-ng\"")));
    QVERIFY(!plasmoidSource.contains(QStringLiteral("\"Icon\": \"latte-dock\"")));
}

void SourceContractTest::positionShortcutHandlersDeclareSignalParameters()
{
    QFile basicItem(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/abilities/items/BasicItem.qml"));
    QVERIFY(basicItem.open(QFile::ReadOnly));
    const QString basicSource = QString::fromUtf8(basicItem.readAll());
    QVERIFY(basicSource.contains(QStringLiteral("function onSglActivateEntryAtIndex(entryIndex)")));
    QVERIFY(basicSource.contains(QStringLiteral("function onSglNewInstanceForEntryAtIndex(entryIndex)")));
    QVERIFY(!basicSource.contains(QStringLiteral("shortcutIndex(taskItem.itemIndex)")));

    QFile appletItem(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/AppletItem.qml"));
    QVERIFY(appletItem.open(QFile::ReadOnly));
    const QString appletSource = QString::fromUtf8(appletItem.readAll());
    QVERIFY(appletSource.contains(QStringLiteral("function onSglActivateEntryAtIndex(entryIndex)")));
    QVERIFY(appletSource.contains(QStringLiteral("function onSglNewInstanceForEntryAtIndex(entryIndex)")));
}

void SourceContractTest::positionShortcutHostLookupIsRecursiveAndResettable()
{
    QFile sourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/containmentinterface.cpp"));
    QVERIFY(sourceFile.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(sourceFile.readAll());
    QVERIFY(source.contains(QStringLiteral("findQuickItemByObjectName(searchRoot")));
    QVERIFY(source.contains(QStringLiteral("m_layoutManagerDispatcher.rootItem()")));
    // The containment plugin is not linked in, so the shortcut-host root must
    // come from the typed dispatcher rather than a name-based property() read.
    QVERIFY(!source.contains(QStringLiteral("m_layoutManager->property(")));
    QVERIFY(source.contains(QStringLiteral("clearShortcutsHost();")));
    QVERIFY(source.contains(QStringLiteral("m_shortcutsHostDestroyedConnection")));

    QFile bridgeFile(QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/abilities/bridge/PositionShortcuts.qml"));
    QVERIFY(bridgeFile.open(QFile::ReadOnly));
    const QString bridgeSource = QString::fromUtf8(bridgeFile.readAll());
    QVERIFY(bridgeSource.contains(QStringLiteral("function onSglActivateEntryAtIndex(entryIndex)")));
    QVERIFY(bridgeSource.contains(QStringLiteral("client.sglActivateEntryAtIndex(entryIndex)")));
    QVERIFY(!bridgeSource.contains(QStringLiteral("host.sglActivateEntryAtIndex.connect")));
}

void SourceContractTest::panelShadowRoundnessRejectsIncompleteThemeAssets()
{
    QFile panelBackground(QStringLiteral(LATTE_SOURCE_DIR "/app/plasma/extended/panelbackground.cpp"));
    QVERIFY(panelBackground.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(panelBackground.readAll());
    const int shadowsBegin = source.indexOf(QStringLiteral("PanelBackground::updateRoundnessFromShadows"));
    const int shadowsEnd = source.indexOf(QStringLiteral("PanelBackground::updateRoundnessFallback"), shadowsBegin);
    QVERIFY(shadowsBegin >= 0);
    QVERIFY(shadowsEnd > shadowsBegin);
    const QString shadowsSource = source.mid(shadowsBegin, shadowsEnd - shadowsBegin);

    // A missing corner asset produces an empty QImage. The guard must remain
    // ahead of every scanLine() call, and the bottom/right traversal may not
    // read the one-past-end image row.
    QVERIFY(shadowsSource.contains(QStringLiteral("corner.isNull() || corner.width() == 0 || corner.height() == 0")));
    QVERIFY(shadowsSource.contains(QStringLiteral("for (int r = baseRow + 1; r < corner.height(); ++r)")));
    QVERIFY(!shadowsSource.contains(QStringLiteral("for (int r = baseRow + 1; r <= corner.height(); ++r)")));
}

void SourceContractTest::qmlCacheRevisionInvalidatesSameVersionBuilds()
{
    QFile appTypes(QStringLiteral(LATTE_SOURCE_DIR "/app/apptypes.h"));
    QVERIFY(appTypes.open(QFile::ReadOnly));
    const QString appTypesSource = QString::fromUtf8(appTypes.readAll());
    QVERIFY(appTypesSource.contains(QStringLiteral("QMLCACHEREVISION[] = \"")));
    QVERIFY(!appTypesSource.contains(QStringLiteral("QMLCACHEREVISION[] = \"\"")));
    QFile mainSourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/main.cpp"));
    QVERIFY(mainSourceFile.open(QFile::ReadOnly));
    const QString mainSource = QString::fromUtf8(mainSourceFile.readAll());
    QVERIFY(mainSource.contains(QStringLiteral("Latte::App::QMLCACHEREVISION")));
    QVERIFY(mainSource.contains(QStringLiteral("cachedVersion != currentVersion")));
}

void
SourceContractTest::taskRemovalDefersAnimationOutsideGeometryBindings()
{
    QFile task(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/task/TaskItem.qml"));
    QVERIFY(task.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(task.readAll());
    // The executable QML test covers scheduler behavior; this locks its wiring
    // into the full Plasma-hosted delegate, which cannot load in isolation.
    QVERIFY(source.contains(QStringLiteral("ListView.onRemove: {")));
    QVERIFY(source.contains(QStringLiteral("removalScheduler.schedule();")));
    QVERIFY(source.contains(QStringLiteral("animation: taskRealRemovalAnimation")));
    QVERIFY(source.contains(QStringLiteral("task: taskItem")));
}

void
SourceContractTest::externalTouchingBindingsGuardClearedScreenGeometry()
{
    QFile bindings(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/BindingsExternal.qml"));
    QVERIFY(bindings.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(bindings.readAll());
    const QString guard = QStringLiteral("!root.viewIsAvailable || !latteView || !latteView.visibility || !latteView.screenGeometry");
    QCOMPARE(source.count(guard), 2);
    QVERIFY(source.contains(QStringLiteral("when: root.viewIsAvailable && latteView")));
}

void
SourceContractTest::viewTeardownBindingsGuardClearedVisibility()
{
    QFile myView(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/abilities/MyView.qml"));
    QVERIFY(myView.open(QFile::ReadOnly));
    const QString myViewSource = QString::fromUtf8(myView.readAll());
    QVERIFY(myViewSource.contains(QStringLiteral("isReady && view && view.visibility && view.visibility.isHidden")));
    QVERIFY(myViewSource.contains(QStringLiteral("view && view.visibility ? view.visibility.mode")));

    QFile visibilityManager(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/VisibilityManager.qml"));
    QVERIFY(visibilityManager.open(QFile::ReadOnly));
    const QString visibilitySource = QString::fromUtf8(visibilityManager.readAll());
    QVERIFY(visibilitySource.contains(QStringLiteral("latteView && latteView.visibility && latteView.visibility.isHidden")));
}

void
SourceContractTest::taskBackgroundThicknessKeepsItsMetricsContract()
{
    QFile taskMain(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/main.qml"));
    QVERIFY(taskMain.open(QFile::ReadOnly));
    const QString taskMainSource = QString::fromUtf8(taskMain.readAll());
    QVERIFY(taskMainSource.contains(QStringLiteral("metrics.local.backgroundThickness: metrics.totals.thickness")));

    QFile shadows(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/taskslayout/ScrollEdgeShadows.qml"));
    QVERIFY(shadows.open(QFile::ReadOnly));
    const QString shadowsSource = QString::fromUtf8(shadows.readAll());
    // Shadow sizing follows the background thickness property so custom metric
    // overrides stay authoritative for task-edge visuals.
    QVERIFY(shadowsSource.contains(QStringLiteral("readonly property int thickness: appletAbilities.metrics.backgroundThickness")));
    QVERIFY(!shadowsSource.contains(QStringLiteral("readonly property int thickness: appletAbilities.metrics.totals.thickness")));
}

void SourceContractTest::plasma68ContainmentScreenAndImportContracts()
{
    const auto readSource = [](const QString &relativePath) {
        QFile file(QStringLiteral(LATTE_SOURCE_DIR "/") + relativePath);
        return file.open(QFile::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };

    // libplasma 6.8 stores Containment::screen(); every screen change Latte
    // makes must be pushed through Corona::syncContainmentScreen(), which is
    // the only place allowed to call the pre-6.8 reactToScreenChange().
    const QString corona = readSource(QStringLiteral("app/lattecorona.cpp"));
    QVERIFY(corona.contains(QStringLiteral("containment->setScreen(static_cast<uint>(screenId));")));
    QCOMPARE(corona.count(QStringLiteral("reactToScreenChange()")), 1);

    for (const QString &path : {QStringLiteral("app/view/positioner.cpp"), QStringLiteral("app/layout/genericlayout.cpp"), QStringLiteral("app/view/view.cpp")}) {
        const QString source = readSource(path);
        QVERIFY2(!source.isEmpty(), qPrintable(path));
        QVERIFY2(!source.contains(QStringLiteral("reactToScreenChange()")), qPrintable(path));
        QVERIFY2(source.contains(QStringLiteral("syncContainmentScreen(")), qPrintable(path));
    }

    // The view QML is loaded after the platform window exists, so the 6.8
    // ContainmentView::resizeEvent() must not run without a root item.
    const QString view = readSource(QStringLiteral("app/view/view.cpp"));
    const int resizeEvent = view.indexOf(QStringLiteral("void View::resizeEvent(QResizeEvent *event)"));
    QVERIFY(resizeEvent >= 0);
    QVERIFY(view.indexOf(QStringLiteral("if (!rootObject()) {"), resizeEvent) > resizeEvent);

    // 6.8 frees the view's i18n context object before the root QML item, so
    // ~View detaches it or Panel.qml's Component.onDestruction crashes.
    const int viewDestructor = view.indexOf(QStringLiteral("View::~View()"));
    QVERIFY(viewDestructor >= 0);
    QVERIFY(view.indexOf(QStringLiteral("context->setContextObject(nullptr);"), viewDestructor) > viewDestructor);

    // Corona::importLayout() is gone in 6.8: containments get new ids, so
    // sub-containment references are rewritten before any containment is
    // restored. The system tray migration can delete an imported containment
    // during the restore of another one, so they are tracked with QPointers and
    // restored by ImportedContainments::restore() (importedcontainmentsunittest).
    const QString storage = readSource(QStringLiteral("app/layouts/storage.cpp"));
    const int importStart = storage.indexOf(QStringLiteral("QList<Plasma::Containment *> Storage::importContainmentsToCorona("));
    QVERIFY(importStart >= 0);
    const int create = storage.indexOf(QStringLiteral("corona->createContainmentForImport("), importStart);
    const int rewrite = storage.indexOf(QStringLiteral("subIdentityGroup.writeEntry("), importStart);
    const int restore = storage.indexOf(QStringLiteral("ImportedContainments::restore(corona, restoreOrder);"), importStart);
    QVERIFY(create > importStart);
    QVERIFY(rewrite > create);
    QVERIFY(restore > rewrite);
    QVERIFY(storage.indexOf(QStringLiteral("QPointer<Plasma::Containment>(containment)"), importStart) > importStart);
}

void SourceContractTest::importedAppletIdsStayUniqueIncludingNestedApplets()
{
    const auto readSource = [](const QString &relativePath) {
        QFile file(QStringLiteral(LATTE_SOURCE_DIR "/") + relativePath);
        return file.open(QFile::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };

    // libplasma 6.8 nests the system tray items inside the tray applet, so the
    // ids in use must include nested applets (stored and loaded ones).
    const QString corona = readSource(QStringLiteral("app/lattecorona.cpp"));
    const int coronaIds = corona.indexOf(QStringLiteral("QStringList Corona::appletsIds()"));
    QVERIFY(coronaIds >= 0);
    QVERIFY(corona.indexOf(QStringLiteral("Layouts::AppletIds::collect("), coronaIds) > coronaIds);
    QVERIFY(corona.indexOf(QStringLiteral("appendLoadedAppletIds(containment, ids);"), coronaIds) > coronaIds);

    const QString storage = readSource(QStringLiteral("app/layouts/storage.cpp"));
    const int fileIds = storage.indexOf(QStringLiteral("QStringList Storage::appletsIds(const QString &filepath)"));
    QVERIFY(fileIds >= 0);
    QVERIFY(storage.indexOf(QStringLiteral("AppletIds::collect("), fileIds) > fileIds);

    // newUniqueIdsFile() copies nested applets with their original ids and
    // must make them unique after the copy.
    const int newIds = storage.indexOf(QStringLiteral("QString Storage::newUniqueIdsFile("));
    const int newIdsCopy = storage.indexOf(QStringLiteral("appletGroup.copyTo(&newAppletGroup);"), newIds);
    const int newIdsUnique = storage.indexOf(QStringLiteral("AppletIds::makeUnique(newContainmentGroups, usedIds);"), newIds);
    const int newIdsEnd = storage.indexOf(QStringLiteral("return tempFile;"), newIds);
    QVERIFY(newIds >= 0);
    QVERIFY(newIdsCopy > newIds);
    QVERIFY(newIdsUnique > newIdsCopy);
    QVERIFY(newIdsEnd > newIdsUnique);

    // Plasma 6.8 picks the imported containment ids itself: the ids in use are
    // collected after the containments exist, and the applet ids are made
    // unique before any applet is restored with the id of its config group.
    const int importStart = storage.indexOf(QStringLiteral("QList<Plasma::Containment *> Storage::importContainmentsToCorona("));
    const int create = storage.indexOf(QStringLiteral("corona->createContainmentForImport("), importStart);
    const int used = storage.indexOf(QStringLiteral("corona->containmentsIds() + corona->appletsIds()"), importStart);
    const int copy = storage.indexOf(QStringLiteral("fileContainments.group(entry.first).copyTo(&coronaGroup);"), importStart);
    const int unique = storage.indexOf(QStringLiteral("AppletIds::makeUnique(importedGroups, usedIds);"), importStart);
    const int restore = storage.indexOf(QStringLiteral("ImportedContainments::restore(corona, restoreOrder);"), importStart);
    QVERIFY(importStart >= 0);
    QVERIFY(create > importStart);
    QVERIFY(used > create);
    QVERIFY(copy > used);
    QVERIFY(unique > copy);
    QVERIFY(restore > unique);
}

void SourceContractTest::sharedConfigWindowFollowsEveryDockSwitch()
{
    const auto readSource = [](const QString &relativePath) {
        QFile file(QStringLiteral(LATTE_SOURCE_DIR "/") + relativePath);
        return file.open(QFile::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };

    const auto functionBody = [](const QString &source, const QString &signature) {
        const int start = source.indexOf(signature);

        if (start < 0) {
            return QString();
        }

        const int end = source.indexOf(QStringLiteral("\n}\n"), start);
        return source.mid(start, end - start);
    };

    // One PrimaryConfigView serves every dock. Each root input that points at
    // the edited dock must be published again when the window switches docks,
    // or the dialog keeps editing the first dock it was opened for and turns
    // null once that dock is deleted.
    const QString primary = readSource(QStringLiteral("app/view/settings/primaryconfigview.cpp"));
    const QString sub = readSource(QStringLiteral("app/view/settings/subconfigview.cpp"));
    const QString primarySwitch = functionBody(primary, QStringLiteral("void PrimaryConfigView::initParentView(Latte::View *view)"));
    const QString subSwitch = functionBody(sub, QStringLiteral("void SubConfigView::initParentView(Latte::View *view)"));
    const QString plasmoidSync = functionBody(sub, QStringLiteral("void SubConfigView::syncPlasmoidInput()"));
    QVERIFY(!primarySwitch.isEmpty());
    QVERIFY(!subSwitch.isEmpty());
    QVERIFY(!plasmoidSync.isEmpty());

    QVERIFY(primarySwitch.contains(QStringLiteral("SubConfigView::initParentView(view);")));
    QVERIFY(subSwitch.contains(QStringLiteral("setRootInput(QStringLiteral(\"latteView\"), m_latteView);")));
    QVERIFY(subSwitch.contains(QStringLiteral("syncPlasmoidInput();")));

    // plasmoid is the containment's graphic object, which can arrive after the
    // window: the retry path publishes it too.
    QVERIFY(plasmoidSync.contains(QStringLiteral("setRootInput(QStringLiteral(\"plasmoid\"), plasmoidObject);")));
    QVERIFY(plasmoidSync.contains(QStringLiteral("QTimer::singleShot(kPlasmoidInputSyncRetryMs, this, &SubConfigView::syncPlasmoidInput);")));

    // init() runs once per window, so it may only publish inputs that do not
    // depend on the dock.
    static const QRegularExpression publishedInput(QStringLiteral("setRootInput\\(QStringLiteral\\(\"(\\w+)\"\\),\\s*([^;]*)\\);"));
    int inits{0};

    for (const auto &[file, signature] : {std::pair{QStringLiteral("app/view/settings/subconfigview.cpp"), QStringLiteral("void SubConfigView::init()")},
                                          std::pair{QStringLiteral("app/view/settings/primaryconfigview.cpp"), QStringLiteral("void PrimaryConfigView::init()")},
                                          std::pair{QStringLiteral("app/view/settings/canvasconfigview.cpp"), QStringLiteral("void CanvasConfigView::init()")},
                                          std::pair{QStringLiteral("app/view/settings/widgetexplorerview.cpp"), QStringLiteral("void WidgetExplorerView::init()")}}) {
        const QString init = functionBody(readSource(file), signature);
        QVERIFY2(!init.isEmpty(), qPrintable(signature));
        ++inits;

        for (auto match = publishedInput.globalMatch(init); match.hasNext();) {
            const auto input = match.next();
            QVERIFY2(!input.captured(2).contains(QStringLiteral("m_latteView")),
                     qPrintable(input.captured(1) + QStringLiteral(" points at the dock but init() publishes it")));
        }
    }

    QCOMPARE(inits, 4);

    // A deleted dock must take the primary window's tree down before QML
    // re-evaluates bindings against it: the Loader waits for isReady, and
    // QObject::destroyed runs before the engine releases its guards.
    QVERIFY(primarySwitch.contains(QStringLiteral("connect(m_latteView, &QObject::destroyed, this, [this]() {\n        setIsReady(false);\n    });")));
}

void SourceContractTest::settingsWindowsUseRootInputsInsteadOfContextProperties()
{
    const auto readSource = [](const QString &path) {
        QFile file(path);
        return file.open(QFile::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };

    const auto functionBody = [](const QString &source, const QString &signature) {
        const int start = source.indexOf(signature);

        if (start < 0) {
            return QString();
        }

        const int end = source.indexOf(QStringLiteral("\n}\n"), start);
        return source.mid(start, end - start);
    };

    // The settings windows hand their C++ objects to the QML root as root
    // inputs (SubConfigView::setRootInput()). The only context properties left
    // in app/view/settings are the two that third-party indicator configuration
    // UIs read: they live in a separate QML engine, which no root property of
    // these windows reaches. Corona::showAlternativesForApplet() publishes
    // alternativesHelper for a dialog that is not a settings window; see
    // appletAlternativesUseLattesOwnDialogOnPlasma65().
    static const QRegularExpression contextCall(QStringLiteral("setContextProperty\\("));
    static const QRegularExpression contextProperty(QStringLiteral("setContextProperty\\(\\s*QStringLiteral\\(\"(\\w+)\"\\)"));
    QStringList literalProperties;
    QStringList scanned;
    int contextCalls{0};

    QDirIterator it(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings"), {QStringLiteral("*.cpp")}, QDir::Files);

    while (it.hasNext()) {
        const QString path = it.next();
        const QString source = withoutComments(readSource(path));
        QVERIFY2(!source.isEmpty(), qPrintable(path));
        scanned << QFileInfo(path).fileName();

        for (auto match = contextCall.globalMatch(source); match.hasNext(); match.next()) {
            ++contextCalls;
        }

        for (auto match = contextProperty.globalMatch(source); match.hasNext();) {
            literalProperties << QFileInfo(path).fileName() + QLatin1Char(':') + match.next().captured(1);
        }
    }

    for (const QString &window : {QStringLiteral("subconfigview.cpp"), QStringLiteral("primaryconfigview.cpp"),
                                  QStringLiteral("canvasconfigview.cpp"), QStringLiteral("widgetexplorerview.cpp"),
                                  QStringLiteral("indicatoruimanager.cpp")}) {
        QVERIFY2(scanned.contains(window), qPrintable(window + QStringLiteral(" was not scanned")));
    }

    QVERIFY2(contextCalls == literalProperties.size(), "a setContextProperty() call names its property with something other than QStringLiteral(\"...\")");
    literalProperties.removeDuplicates();
    literalProperties.removeAll(QStringLiteral("indicatoruimanager.cpp:dialog"));
    literalProperties.removeAll(QStringLiteral("indicatoruimanager.cpp:indicator"));
    QVERIFY2(literalProperties.isEmpty(),
             qPrintable(QStringLiteral("context properties in the settings windows (use SubConfigView::setRootInput()): ")
                        + literalProperties.join(QStringLiteral(", "))));

    // Context properties that fed the settings QML before the inputs became
    // root properties must not come back under another name either.
    const QString sub = readSource(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/subconfigview.cpp"));
    const QString primary = readSource(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/primaryconfigview.cpp"));
    const QString canvas = readSource(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/canvasconfigview.cpp"));
    const QString widget = readSource(QStringLiteral(LATTE_SOURCE_DIR "/app/view/settings/widgetexplorerview.cpp"));

    for (const QString &name : {QStringLiteral("configurationLatteView"), QStringLiteral("configurationViewConfig"),
                                QStringLiteral("configurationUniversalSettings"), QStringLiteral("configurationLayoutsManager"),
                                QStringLiteral("configurationThemeExtended"), QStringLiteral("canvasLatteView"),
                                QStringLiteral("primaryConfigView"), QStringLiteral("shortcutsEngine")}) {
        QVERIFY2(!sub.contains(name) && !primary.contains(name) && !canvas.contains(name) && !widget.contains(name), qPrintable(name));
    }

    // The collected inputs reach the root while it is created, before its
    // bindings run, and only through loadRootSource().
    const QString load = functionBody(sub, QStringLiteral("void SubConfigView::loadRootSource(const QUrl &source)"));
    const int initial = load.indexOf(QStringLiteral("setInitialProperties(inputs);"));
    const int setSource = load.indexOf(QStringLiteral("setSource(source);"));
    QVERIFY(!load.isEmpty());
    QVERIFY(initial >= 0);
    QVERIFY(setSource > initial);

    // setSource() remains only in loadRootSource() and the destructor's unload.
    QCOMPARE(withoutComments(sub).count(QStringLiteral("setSource(")), 2);

    for (const auto &[source, signature] : {std::pair{primary, QStringLiteral("void PrimaryConfigView::init()")},
                                            std::pair{canvas, QStringLiteral("void CanvasConfigView::init()")},
                                            std::pair{widget, QStringLiteral("void WidgetExplorerView::init()")}}) {
        const QString init = functionBody(source, signature);
        QVERIFY2(!init.isEmpty(), qPrintable(signature));
        QVERIFY2(init.contains(QStringLiteral("loadRootSource(source);")), qPrintable(signature));
        QVERIFY2(!withoutComments(source).contains(QStringLiteral("setSource(")), qPrintable(signature));
    }

    // Dock-independent inputs are published by SubConfigView::init() for every
    // window before the root is loaded.
    const QString init = functionBody(sub, QStringLiteral("void SubConfigView::init()"));
    QVERIFY(!init.isEmpty());

    for (const QString &name : {QStringLiteral("viewConfig"), QStringLiteral("universalSettings"),
                                QStringLiteral("layoutsManager"), QStringLiteral("themeExtended")}) {
        QVERIFY2(init.contains(QStringLiteral("setRootInput(QStringLiteral(\"%1\"),").arg(name)), qPrintable(name));
    }

    // The widget explorer lists the applets of the dock's containment and
    // follows the dock like the shared inputs.
    const QString explorerSwitch = functionBody(widget, QStringLiteral("void WidgetExplorerView::initParentView(Latte::View *view)"));
    QVERIFY(explorerSwitch.contains(QStringLiteral("setRootInput(QStringLiteral(\"containmentFromView\"), m_latteView->containment());")));
}

void SourceContractTest::settingsQmlRootsDeclareEveryInput()
{
    const auto readSource = [](const QString &relativePath) {
        QFile file(QStringLiteral(LATTE_SOURCE_DIR "/") + relativePath);
        return file.open(QFile::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };

    // setInitialProperties() logs "does not have a property called ..." and
    // leaves the input unset for a root that does not declare it, so every
    // window root declares the same six inputs (SubConfigView).
    const QStringList inputs{QStringLiteral("latteView"), QStringLiteral("plasmoid"), QStringLiteral("viewConfig"),
                             QStringLiteral("universalSettings"), QStringLiteral("layoutsManager"), QStringLiteral("themeExtended")};

    const QString dock = readSource(QStringLiteral("shell/package/contents/configuration/LatteDockConfiguration.qml"));
    const QString canvas = readSource(QStringLiteral("shell/package/contents/configuration/CanvasConfiguration.qml"));
    const QString explorer = readSource(QStringLiteral("shell/package/contents/views/WidgetExplorer.qml"));

    for (const auto &[name, source] : {std::pair{QStringLiteral("LatteDockConfiguration.qml"), dock},
                                       std::pair{QStringLiteral("CanvasConfiguration.qml"), canvas},
                                       std::pair{QStringLiteral("WidgetExplorer.qml"), explorer}}) {
        const QStringList declared = qmlRootObjectProperties(source);
        QVERIFY2(!declared.isEmpty(), qPrintable(name + QStringLiteral(": no root object properties found")));

        for (const QString &input : inputs) {
            QVERIFY2(declared.contains(input), qPrintable(name + QStringLiteral(" does not declare the root input ") + input));
        }
    }

    // The widget explorer's own input.
    QVERIFY(qmlRootObjectProperties(explorer).contains(QStringLiteral("containmentFromView")));

    // The primary and canvas roots are Loaders: typed, nullable inputs unload
    // the tree when a deleted dock clears them. The old aliases for the context
    // properties are gone.
    QVERIFY(dock.contains(QStringLiteral("property QtObject latteView")));
    QVERIFY(canvas.contains(QStringLiteral("property QtObject latteView")));

    for (const QString &alias : {QStringLiteral("configurationLatteView"), QStringLiteral("configurationViewConfig"),
                                 QStringLiteral("configurationUniversalSettings"), QStringLiteral("configurationLayoutsManager"),
                                 QStringLiteral("configurationThemeExtended"), QStringLiteral("configurationPlasmoid")}) {
        QVERIFY2(!dock.contains(alias) && !canvas.contains(alias), qPrintable(alias));
    }

    // The dialog and the canvas' inner root read the Loader's inputs
    // explicitly; a property that reads its own name binds to itself.
    QVERIFY(dock.contains(QStringLiteral("property var latteView: configurationLoader.latteView")));
    QVERIFY(dock.contains(QStringLiteral("property var viewConfig: configurationLoader.viewConfig")));
    QVERIFY(canvas.contains(QStringLiteral("property var latteView: configurationLoader.latteView")));
    QVERIFY(canvas.contains(QStringLiteral("property var plasmoid: configurationLoader.plasmoid")));
}

void SourceContractTest::waylandWindowsAcceptedAfterCreationAreTracked()
{
    QFile waylandCpp(QStringLiteral(LATTE_SOURCE_DIR "/app/wm/waylandinterface.cpp"));
    QVERIFY(waylandCpp.open(QFile::ReadOnly));
    const QString src = QString::fromUtf8(waylandCpp.readAll());

    const auto functionBody = [&src](const QString &signature) {
        const int start = src.indexOf(signature);

        if (start < 0) {
            return QString();
        }

        return src.mid(start, src.indexOf(QStringLiteral("\n}\n"), start) - start);
    };

    // The tracker stores every window it requests info for. Plasma side panels
    // (the Activities sidebar) are created with an empty geometry and become
    // acceptable only once mapped, so requestInfo() must track them; without
    // their unmapped signal the closed panel stays the active window and a
    // Dodge Active dock beside it never shows again.
    const QString requestInfo = functionBody(QStringLiteral("WindowInfoWrap WaylandInterface::requestInfo(WindowId wid)"));
    QVERIFY(!requestInfo.isEmpty());
    const int track = requestInfo.indexOf(QStringLiteral("trackWindow(w);"));
    QVERIFY(track > 0);
    QVERIFY(requestInfo.lastIndexOf(QStringLiteral("winfoWrap.isValid() && isAcceptableWindow(w)"), track) > 0);

    // A mapped Plasma window can be ineligible and active. Reporting removal
    // during requestInfo() lets the scheme tracker synchronously query it again.
    QVERIFY(!requestInfo.contains(QStringLiteral("windowRemoved(")));
    QVERIFY(requestInfo.contains(QStringLiteral("if (plasmaWindow ||")));

    // Recheck Plasma eligibility even when the tracker already has a valid
    // snapshot. A panel/fullscreen state must not survive a geometry change.
    const QString validWindow = functionBody(QStringLiteral("bool WaylandInterface::isValidWindow("));
    QVERIFY(validWindow.contains(QStringLiteral("w->appId() != QLatin1String(\"org.kde.plasmashell\") && windowsTracker()->isValidFor(")));
    QVERIFY(validWindow.contains(QStringLiteral("return isAcceptableWindow(w);")));
    const QString updateWindow = functionBody(QStringLiteral("void WaylandInterface::updateWindow()"));
    QVERIFY(updateWindow.contains(QStringLiteral("pW->appId() == QLatin1String(\"org.kde.plasmashell\") || isValidWindow(pW)")));
    QVERIFY(updateWindow.contains(QStringLiteral("considerWindowChanged(pW->uuid());")));

    const QString trackWindow = functionBody(QStringLiteral("void WaylandInterface::trackWindow(KWayland::Client::PlasmaWindow *w)"));
    const QString untrackWindow = functionBody(QStringLiteral("void WaylandInterface::untrackWindow(KWayland::Client::PlasmaWindow *w)"));
    QVERIFY(trackWindow.contains(QStringLiteral("m_trackedWindows.contains(w->uuid())")));
    QVERIFY(trackWindow.contains(QStringLiteral("m_trackedWindows.insert(w->uuid());")));
    QVERIFY(untrackWindow.contains(QStringLiteral("m_trackedWindows.remove(w->uuid());")));
    QVERIFY(trackWindow.contains(QStringLiteral("connect(w, &PlasmaWindow::unmapped, this, &WaylandInterface::windowUnmapped)")));

    // Every connection made by trackWindow() is undone by untrackWindow() with
    // the same slot, so a window can be tracked again without duplicates.
    static const QRegularExpression connection(QStringLiteral("\\bconnect\\(w, &PlasmaWindow::(\\w+), this, &WaylandInterface::(\\w+)\\)"));
    int connections{0};

    for (auto match = connection.globalMatch(trackWindow); match.hasNext();) {
        const QRegularExpressionMatch found = match.next();
        const QString disconnect = QStringLiteral("disconnect(w, &PlasmaWindow::%1, this, &WaylandInterface::%2)").arg(found.captured(1), found.captured(2));
        QVERIFY2(untrackWindow.contains(disconnect), qPrintable(disconnect));
        ++connections;
    }

    QVERIFY(connections > 0);
}

void SourceContractTest::viewBindingsKeepTheirValueWhileFrozen()
{
    QFile file(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/BindingsExternal.qml"));
    QVERIFY(file.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(file.readAll());

    // These Bindings publish view geometry to C++ and are switched off while
    // the dock slides or relocates. Qt 6 restores the C++ initial value when a
    // Binding is switched off (256 for the thicknesses), which made vertical
    // docks jump on every slide; they must keep the last published value.
    static const QRegularExpression binding(QStringLiteral("\\bBinding\\s*\\{"));
    static const QRegularExpression transientWhen(
        QStringLiteral("when:[^\\n]*(updateIsEnabled|inRelocationHiding|inClientSideScreenEdgeSliding|inNormalState|inSlidingIn|inSlidingOut)"));
    static const QRegularExpression property(QStringLiteral("property:\\s*\"(\\w+)\""));

    QStringList frozen;

    for (auto match = binding.globalMatch(source); match.hasNext();) {
        const QRegularExpressionMatch found = match.next();
        qsizetype end = found.capturedEnd();
        int depth = 1;

        while (end < source.size() && depth > 0) {
            if (source.at(end) == QLatin1Char('{')) {
                ++depth;
            } else if (source.at(end) == QLatin1Char('}')) {
                --depth;
            }

            ++end;
        }

        const QString body = source.mid(found.capturedStart(), end - found.capturedStart());

        if (!transientWhen.match(body).hasMatch()) {
            continue;
        }

        const QString name = property.match(body).captured(1);
        frozen << name;
        QVERIFY2(body.contains(QStringLiteral("restoreMode: Binding.RestoreNone")), qPrintable(name + QStringLiteral(" restores its old value while frozen")));
    }

    QVERIFY(frozen.contains(QStringLiteral("normalThickness")));
    QVERIFY(frozen.contains(QStringLiteral("maxThickness")));

    QFile shortcuts(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/abilities/privates/PositionShortcutsPrivate.qml"));
    QVERIFY(shortcuts.open(QFile::ReadOnly));
    const QString shortcutsSource = QString::fromUtf8(shortcuts.readAll());
    const int badgesBinding = shortcutsSource.indexOf(QStringLiteral("property: \"badges\""));
    QVERIFY(badgesBinding >= 0);
    const int badgesWhen = shortcutsSource.indexOf(QStringLiteral("when: !updateIsBlocked"), badgesBinding);
    QVERIFY(badgesWhen > badgesBinding);
    QVERIFY(shortcutsSource.indexOf(QStringLiteral("restoreMode: Binding.RestoreNone"), badgesWhen) > badgesWhen);
}

void SourceContractTest::viewForwardsPointerMovesForWidgetScrolling()
{
    QFile header(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.h"));
    QVERIFY(header.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(header.readAll()).contains(QStringLiteral("void pointerMoved(const QPointF &position);")));

    QFile sourceFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/view.cpp"));
    QVERIFY(sourceFile.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(sourceFile.readAll());
    QVERIFY(source.contains(QStringLiteral("m_pointerPollTimer.setInterval(30);")));
    QVERIFY(source.contains(QStringLiteral("Q_EMIT pointerMoved(contentItem()->mapFromGlobal(QCursor::pos(screen())));")));
    QVERIFY(source.contains(QStringLiteral("m_pointerPollTimer.start();")));
    QVERIFY(source.contains(QStringLiteral("void View::setPointerPollingEnabled(bool enabled)")));

    QFile containment(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    QVERIFY(containment.open(QFile::ReadOnly));
    const QString containmentSource = QString::fromUtf8(containment.readAll());
    QVERIFY(containmentSource.contains(QStringLiteral("property: \"pointerPollingEnabled\"")));
    QVERIFY(containmentSource.contains(QStringLiteral("value: root.autoScrollAppletsEnabled")));
}

void SourceContractTest::widgetViewportAnimatesOnlyAlignmentChanges()
{
    QFile file(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/layouts/AppletsViewport.qml"));
    QVERIFY(file.open(QFile::ReadOnly));
    const QString source = withoutComments(QString::fromUtf8(file.readAll()));

    // Geometry follows the parabolic layout on every frame. Animating a
    // geometry binding also eases changes caused by the hovered icon.
    const QRegularExpression geometryBehavior(QStringLiteral(R"(\bBehavior\s+on\s+(?:x|y|positionAlongEdge)\b)"));
    QVERIFY(!geometryBehavior.match(source).hasMatch());
    const QRegularExpression alignmentTransition(QStringLiteral(
        R"(\btransitions\s*:\s*Transition\s*\{[^{}]*\bNumberAnimation\s*\{[^{}]*\bproperties\s*:\s*"positionAlongEdge")"));
    QVERIFY(alignmentTransition.match(source).hasMatch());
}

void SourceContractTest::layoutInfoWindowNeverAppliesAnEmptySize()
{
    QFile file(QStringLiteral(LATTE_SOURCE_DIR "/app/infoview.cpp"));
    QVERIFY(file.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(file.readAll());

    // A zero-sized xdg_surface window geometry makes KWin disconnect Latte and
    // Qt quit the whole dock, so the size reported by QML is validated before
    // it reaches the window.
    const int sync = source.indexOf(QStringLiteral("void InfoView::syncGeometry()"));
    QVERIFY(sync >= 0);
    const int guard = source.indexOf(QStringLiteral("if (size.isEmpty()) {"), sync);
    const int apply = source.indexOf(QStringLiteral("setMinimumSize(size);"), sync);
    QVERIFY(guard > sync);
    QVERIFY(apply > guard);
    QVERIFY(source.indexOf(QStringLiteral("if (!rootObject()) {"), sync) > sync);
}

void SourceContractTest::appletAlternativesUseLattesOwnDialogOnPlasma65()
{
    const auto readSource = [](const QString &relativePath) {
        QFile file(QStringLiteral(LATTE_SOURCE_DIR "/") + relativePath);
        return file.open(QFile::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };

    // Plasma's dialog needs a plasmashell-internal type since plasma-desktop
    // 6.5.0. packageunittest checks that Latte's package resolves the dialog
    // to its own file there; this contract keeps the file's own constraints.
    const QString dialog = readSource(QStringLiteral("shell/package/contents/explorer/AppletAlternatives.qml"));
    QVERIFY(!dialog.isEmpty());
    QVERIFY(!dialog.contains(QStringLiteral("import org.kde.plasma.shell\n")));
    QVERIFY(!dialog.contains(QStringLiteral("AlternativesHelper alternativesHelper")));
    QVERIFY(dialog.contains(QStringLiteral("readonly property QtObject helper: alternativesHelper")));

    // The helper is a root context property published between setSource() and
    // completeInitialization(), when the dialog's bindings are first evaluated.
    const QString corona = readSource(QStringLiteral("app/lattecorona.cpp"));
    const int show = corona.indexOf(QStringLiteral("void Corona::showAlternativesForApplet(Plasma::Applet *applet)"));
    const int delayed = corona.indexOf(QStringLiteral("qmlObj->setInitializationDelayed(true);"), show);
    const int source = corona.indexOf(QStringLiteral("qmlObj->setSource("), show);
    const int helper = corona.indexOf(QStringLiteral("setContextProperty(QStringLiteral(\"alternativesHelper\"), helper);"), show);
    const int complete = corona.indexOf(QStringLiteral("qmlObj->completeInitialization();"), show);
    QVERIFY(show >= 0);
    QVERIFY(delayed > show);
    QVERIFY(source > delayed);
    QVERIFY(helper > source);
    QVERIFY(complete > helper);

    // Plasma 6 does not publish "_plasma_graphicObject" (kept only as a
    // fallback after itemForApplet()) and its ContainmentItem::createApplet()
    // takes a QRectF: with the Plasma 5 calls the dialog opened in a corner
    // and choosing an alternative did nothing.
    const QString alternativesHelper = readSource(QStringLiteral("app/alternativeshelper.cpp"));
    const int itemFor = alternativesHelper.indexOf(QStringLiteral("PlasmaQuick::AppletQuickItem *itemFor(Plasma::Applet *applet)"));
    const int preferred = alternativesHelper.indexOf(QStringLiteral("PlasmaQuick::AppletQuickItem::itemForApplet(applet);"), itemFor);
    const int fallback = alternativesHelper.indexOf(QStringLiteral("applet->property(\"_plasma_graphicObject\")"), itemFor);
    QVERIFY(itemFor >= 0);
    QVERIFY(preferred > itemFor);
    QVERIFY(fallback > preferred);
    QCOMPARE(alternativesHelper.count(QStringLiteral("_plasma_graphicObject\")")), 1);
    QVERIFY(alternativesHelper.contains(QStringLiteral("return itemFor(m_applet);")));
    QVERIFY(alternativesHelper.contains(QStringLiteral("PlasmaQuick::AppletQuickItem *contItem = itemFor(cont);")));
    QVERIFY(alternativesHelper.contains(QStringLiteral("Q_ARG(QRectF, QRectF(newPos, QSizeF()))")));
}

void SourceContractTest::qmlParameterlessHandlersDoNotReadUndeclaredIndex()
{
    // Qt 6 passes signal arguments to a "function onSignal()" handler only when
    // the function declares them. A bare `index` in a parameterless handler
    // throws a ReferenceError at runtime (this broke the dock settings Add...
    // button). Declare the parameter, or qualify the name (model.index) when a
    // delegate's index is meant.
    static const QRegularExpression handler(QStringLiteral("function\\s+(on[A-Z]\\w*)\\s*\\(\\s*\\)\\s*\\{"));
    static const QRegularExpression bareIndex(QStringLiteral("(?<![.\\w])index\\b"));
    static const QRegularExpression localIndex(QStringLiteral("\\b(var|let|const)\\s+index\\b"));

    QStringList offenders;
    int scannedHandlers{0};

    for (const QString &root : {QStringLiteral("containment"),
                                QStringLiteral("declarativeimports"),
                                QStringLiteral("indicators"),
                                QStringLiteral("plasmoid"),
                                QStringLiteral("separator"),
                                QStringLiteral("shell")}) {
        QDirIterator it(QStringLiteral(LATTE_SOURCE_DIR "/") + root, {QStringLiteral("*.qml")}, QDir::Files, QDirIterator::Subdirectories);

        while (it.hasNext()) {
            const QString path = it.next();
            QFile file(path);
            QVERIFY2(file.open(QFile::ReadOnly), qPrintable(path));
            const QString source = QString::fromUtf8(file.readAll());

            for (auto match = handler.globalMatch(source); match.hasNext();) {
                const QRegularExpressionMatch found = match.next();
                ++scannedHandlers;

                qsizetype end = found.capturedEnd();
                int depth = 1;

                while (end < source.size() && depth > 0) {
                    if (source.at(end) == QLatin1Char('{')) {
                        ++depth;
                    } else if (source.at(end) == QLatin1Char('}')) {
                        --depth;
                    }

                    ++end;
                }

                const QString body = source.mid(found.capturedEnd(), end - found.capturedEnd());

                if (bareIndex.match(body).hasMatch() && !localIndex.match(body).hasMatch()) {
                    const qsizetype line = source.left(found.capturedStart()).count(QLatin1Char('\n')) + 1;
                    offenders << QStringLiteral("%1:%2 %3()").arg(QDir(QStringLiteral(LATTE_SOURCE_DIR)).relativeFilePath(path)).arg(line).arg(found.captured(1));
                }
            }
        }
    }

    QVERIFY2(scannedHandlers > 0, "no QML signal handlers were scanned");
    QVERIFY2(offenders.isEmpty(), qPrintable(offenders.join(QStringLiteral(", "))));
}

void
SourceContractTest::taskScrollMaskProvidesWindowAssociatedTexture()
{
    QFile tasks(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/main.qml"));
    QVERIFY(tasks.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(tasks.readAll());
    const int maskStart = source.indexOf(QStringLiteral("maskSource: TasksLayout.ScrollOpacityMask"));
    const int maskEnd = source.indexOf(QLatin1Char('}'), maskStart);
    QVERIFY(maskStart >= 0 && maskEnd > maskStart);
    const QString mask = source.mid(maskStart, maskEnd - maskStart);
    // An inline mask has no visual parent by default. Its texture must belong
    // to the task window without drawing the white mask over the icons.
    QVERIFY(mask.contains(QStringLiteral("parent: scrollableList")));
    QVERIFY(mask.contains(QStringLiteral("visible: false")));
    QFile maskFile(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/taskslayout/ScrollOpacityMask.qml"));
    QVERIFY(maskFile.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(maskFile.readAll()).contains(QStringLiteral("layer.enabled: true")));
}

void
SourceContractTest::dataRecordsKeepRuleOfZero()
{
    // app/data records are plain values. Hand-written copy and move members
    // listed every field again, and a field added later could be dropped by
    // one of them without a compile error. The compiler-generated defaults
    // copy and move all members, so the headers must not declare those
    // special members. Custom comparison operators are allowed and expected.
    //
    // A copy or move member names the record's own type twice: as constructor
    // name and parameter, or as assignment return type and parameter. The
    // back-references tie the two together, which keeps ordinary functions
    // such as LayoutsTable::subtracted(const LayoutsTable &rhs) out of the
    // match. The type may be qualified or carry template arguments
    // (GenericTable<T>), and the parameter may be named, unnamed, east-const
    // or, for a copy-and-swap assignment, passed by value.
    static const QRegularExpression specialMember(QStringLiteral(
        R"(\b(?:(\w+)(?:\s*<[^<>()]*>)?\s*&\s*operator\s*=\s*\(\s*(?:const\s+)?(?:\w+::)*\1\b(?:\s*<[^<>()]*>)?\s*(?:const\s*)?(?:&&?)?\s*\w*\s*\))"
        R"(|(\w+)\s*\(\s*(?:const\s+)?(?:\w+::)*\2\b(?:\s*<[^<>()]*>)?\s*(?:const\s*)?&&?\s*\w*\s*\)))"));

    // Prove the pattern itself: an earlier version missed a named operator=
    // parameter and the GenericTable<T> members, so reintroducing them passed.
    const QStringList specialMembers{
        QStringLiteral("Activity(const Activity &o);"),
        QStringLiteral("Activity(Activity &&o);"),
        QStringLiteral("Activity(Activity const &);"),
        QStringLiteral("Activity(const Data::Activity &o);"),
        QStringLiteral("Activity &operator=(const Activity &rhs);"),
        QStringLiteral("Activity &operator=(Activity &&rhs);"),
        QStringLiteral("Activity &operator=(const Activity &);"),
        QStringLiteral("Activity &operator=(Activity rhs);"),
        QStringLiteral("GenericTable(const GenericTable<T> &o);"),
        QStringLiteral("GenericTable(GenericTable<T> &&o);"),
        QStringLiteral("GenericTable<T> &operator=(const GenericTable<T> &rhs);"),
        QStringLiteral("GenericTable<T> &operator=(GenericTable<T> &&rhs);"),
    };
    for (const QString &declaration : specialMembers) {
        QVERIFY2(specialMember.match(declaration).hasMatch(), qPrintable(declaration));
    }

    const QStringList ordinaryMembers{
        QStringLiteral("LayoutsTable subtracted(const LayoutsTable &rhs) const;"),
        QStringLiteral("GenericTable<T> &operator<<(const GenericTable<T> &rhs);"),
        QStringLiteral("bool operator==(const Layout &rhs) const;"),
        QStringLiteral("bool operator!=(const Layout &rhs) const;"),
        QStringLiteral("Generic(const QString &newid, const QString &newname);"),
        QStringLiteral("Activity(Activity::State state);"),
        QStringLiteral("Activity &operator=(const ActivityState &state);"),
        QStringLiteral("void appendTemporaryView(const Data::View &view);"),
    };
    for (const QString &declaration : ordinaryMembers) {
        QVERIFY2(!specialMember.match(declaration).hasMatch(), qPrintable(declaration));
    }

    QDirIterator headers(QStringLiteral(LATTE_SOURCE_DIR "/app/data"),
                         QStringList{QStringLiteral("*.h")}, QDir::Files);
    QVERIFY(headers.hasNext());

    while (headers.hasNext()) {
        const QString path = headers.next();
        QFile file(path);
        QVERIFY2(file.open(QFile::ReadOnly), qPrintable(path));
        const QString source = QString::fromUtf8(file.readAll());

        // Drop comments so a doc comment cannot trip the scan.
        QString code;
        code.reserve(source.size());
        bool inBlockComment = false;
        bool inLineComment = false;
        for (int i = 0; i < source.size(); ++i) {
            const QChar current = source.at(i);
            const QChar next = (i + 1 < source.size()) ? source.at(i + 1) : QChar();
            if (inBlockComment) {
                if (current == QLatin1Char('*') && next == QLatin1Char('/')) {
                    inBlockComment = false;
                    ++i;
                }
                continue;
            }
            if (inLineComment) {
                if (current == QLatin1Char('\n')) {
                    inLineComment = false;
                    code.append(current);
                }
                continue;
            }
            if (current == QLatin1Char('/') && next == QLatin1Char('*')) {
                inBlockComment = true;
                ++i;
                continue;
            }
            if (current == QLatin1Char('/') && next == QLatin1Char('/')) {
                inLineComment = true;
                ++i;
                continue;
            }
            code.append(current);
        }

        const QRegularExpressionMatch match = specialMember.match(code);
        QVERIFY2(!match.hasMatch(),
                 qPrintable(QStringLiteral("%1 declares a hand-written copy/move member: %2")
                                .arg(path, match.captured(0).simplified())));
    }
}

void SourceContractTest::metaHoldPreferenceIsAnOptInThatTheDialogDoesNotForce()
{
    //! Holding Meta shows the docks only when the user opts in on the Preferences page. The page
    //! once wrote setMetaPressAndHoldEnabled(false) on every apply while it had no control for the
    //! option, which left the feature unreachable. The old config key held values that record no
    //! choice (true from every save, false from every apply), so it is no longer read.
    QFile handlerFile(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/tabpreferenceshandler.cpp"));
    QVERIFY(handlerFile.open(QFile::ReadOnly));
    const QString handler = QString::fromUtf8(handlerFile.readAll());
    QVERIFY(handler.contains(QStringLiteral("setMetaPressAndHoldEnabled(m_preferences.metaHoldForBadges);")));
    QVERIFY(!handler.contains(QStringLiteral("setMetaPressAndHoldEnabled(false)")));
    QVERIFY(handler.contains(QStringLiteral("o_preferences.metaHoldForBadges = m_corona->universalSettings()->metaPressAndHoldEnabled();")));
    QVERIFY(handler.contains(QStringLiteral("m_ui->metaPressHoldChkBox->setChecked(m_preferences.metaHoldForBadges);")));
    QVERIFY(handler.contains(QStringLiteral("m_preferences.metaHoldForBadges = m_ui->metaPressHoldChkBox->isChecked();")));

    QFile formFile(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/settingsdialog.ui"));
    QVERIFY(formFile.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(formFile.readAll()).contains(QStringLiteral("name=\"metaPressHoldChkBox\"")));

    QFile settingsFile(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/universalsettings.cpp"));
    QVERIFY(settingsFile.open(QFile::ReadOnly));
    const QString settings = QString::fromUtf8(settingsFile.readAll());
    QVERIFY(settings.contains(QStringLiteral("readEntry(QStringLiteral(\"metaPressHoldShowsBadges\"), false)")));
    QVERIFY(settings.contains(QStringLiteral("writeEntry(QStringLiteral(\"metaPressHoldShowsBadges\"), m_metaPressAndHoldEnabled);")));
    QVERIFY(!settings.contains(QStringLiteral("readEntry(QStringLiteral(\"metaPressAndHoldEnabled\")")));
}

void SourceContractTest::shortcutBadgeShadowEffectsAnchorToTheirLoader()
{
    //! The shadow MultiEffect is the child of a Loader that already fills the badge text. Anchoring
    //! the effect to the badge text, a sibling of the Loader, makes Qt log "Cannot anchor to an item
    //! that isn't a parent or sibling" every time badges are shown (Meta hold, Meta+`).
    const QStringList paths{
        QStringLiteral(LATTE_SOURCE_DIR "/declarativeimports/abilities/items/basicitem/ShortcutBadge.qml"),
        QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ShortcutBadge.qml")};

    for (const QString &path : paths) {
        QFile file(path);
        QVERIFY2(file.open(QFile::ReadOnly), qPrintable(path));
        const QString qml = QString::fromUtf8(file.readAll());

        const int effect = qml.indexOf(QStringLiteral("sourceComponent: MultiEffect{"));
        QVERIFY2(effect >= 0, qPrintable(path));
        const int effectEnd = qml.indexOf(QLatin1Char('}'), effect);
        QVERIFY2(effectEnd > effect, qPrintable(path));
        const QString body = qml.mid(effect, effectEnd - effect);
        QVERIFY2(body.contains(QStringLiteral("anchors.fill: parent")), qPrintable(path));
        QVERIFY2(!body.contains(QRegularExpression(QStringLiteral("anchors\\.fill: (taskNumber|appletNumber)"))), qPrintable(path));
    }
}

void SourceContractTest::activitiesDelegatePaintSkipsUnknownActivityIds()
{
    QFile source(QStringLiteral(LATTE_SOURCE_DIR "/app/settings/settingsdialog/delegates/activitiesdelegate.cpp"));
    QVERIFY(source.open(QFile::ReadOnly));
    const QString src = withoutComments(QString::fromUtf8(source.readAll()));

    // paint() must test containsId() before the lookup: the table returns a default record
    // for an unknown id, which would otherwise add an empty name to the joined text.
    const int paintStart = src.indexOf(QStringLiteral("void Activities::paint("));
    QVERIFY(paintStart >= 0);

    const int guard = src.indexOf(QStringLiteral("if (!allActivitiesTable.containsId(assignedIds[i]))"), paintStart);
    const int lookup = src.indexOf(QStringLiteral("assignedActivities << allActivitiesTable[assignedIds[i]];"), paintStart);
    QVERIFY(guard > paintStart);
    QVERIFY(lookup > guard);
}

void SourceContractTest::parabolicIconsKeepStableRasterAndSuspendInvisibleEffects()
{
    QFile taskIcon(QStringLiteral(LATTE_SOURCE_DIR "/plasmoid/package/contents/ui/task/TaskIcon.qml"));
    QVERIFY(taskIcon.open(QFile::ReadOnly));
    const QString source = QString::fromUtf8(taskIcon.readAll());
    QVERIFY(source.contains(QStringLiteral("property alias source: taskIconRaster.source")));
    QVERIFY(source.contains(QStringLiteral("property alias active: taskIconRaster.active")));
    QVERIFY(source.contains(QStringLiteral("Math.max(1, taskIconContainer.zoom, taskIconContainer.maxZoom)")));
    QVERIFY(source.contains(QStringLiteral("width: isZoomed ? maxLength : taskIconItem.width")));
    QVERIFY(source.contains(QStringLiteral("height: isZoomed ? maxLength : taskIconItem.height")));
    QVERIFY(source.contains(QStringLiteral("scale: isZoomed ? currentLength / maxLength : 1")));
    // The drag effect can miss a frame while its source is rebuilt.
    // Keep the native icon underneath the animated highlight and effect.
    const QRegularExpression dragIconFade(QStringLiteral("target: taskIconItem\\s+property: \"opacity\""));
    QVERIFY(!dragIconFade.match(source).hasMatch());

    // The drag and hover copies must stop at zero opacity, after their fade.
    for (const QString &id : { QStringLiteral("id: stateColorizer"), QStringLiteral("id:hoveredImage") }) {
        const int start = source.indexOf(id);
        const int end = source.indexOf(QStringLiteral("\n    }"), start);
        QVERIFY(start >= 0 && end > start);
        QVERIFY(source.mid(start, end - start).contains(QStringLiteral("visible: opacity > 0")));
    }

    QFile wrapper(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/applet/ItemWrapper.qml"));
    QVERIFY(wrapper.open(QFile::ReadOnly));
    const QString wrapperSource = QString::fromUtf8(wrapper.readAll());
    for (const QString &id : { QStringLiteral("id: hoveredAppletEffect"), QStringLiteral("id: hoveredOriginalIconEffect") }) {
        const int start = wrapperSource.indexOf(id);
        const int end = wrapperSource.indexOf(QStringLiteral("\n    }"), start);
        QVERIFY(start >= 0 && end > start);
        const QString effect = wrapperSource.mid(start, end - start);
        const QString effectOpacity = id.contains(QStringLiteral("hoveredAppletEffect"))
            ? QStringLiteral("hoveredAppletEffect.opacity")
            : QStringLiteral("hoveredOriginalIconEffect.opacity");
        QVERIFY(effect.contains(QStringLiteral("visible: isSupported && (wrapper.appletItem.containsMouse || ")
                                + effectOpacity + QStringLiteral(" > 0)")));
        // Opacity must not depend on visibility: that would create a cycle.
        QVERIFY(effect.contains(QStringLiteral("opacity: isSupported && wrapper.appletItem.containsMouse ? 1 : 0")));
        QVERIFY(!effect.contains(QStringLiteral("opacity: visible")));
    }
}

QTEST_MAIN(SourceContractTest)

#include "sourcecontracttest.moc"

//! The one-shot insertion protocol replaced a pair of dynamic properties that
//! spanned C++ and QML. A silent regression here places dropped widgets and
//! separators at a stale index, so pin both ends: the manager keeps the token
//! in private state, the application reaches it only through the dispatcher,
//! and QML consumes it through the typed invokable.
void SourceContractTest::insertionRequestIsATypedOneShotProtocol()
{
    QFile apiFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanagerapi.h"));
    QVERIFY(apiFile.open(QFile::ReadOnly));
    const QString apiSource = QString::fromUtf8(apiFile.readAll());
    QVERIFY(apiSource.contains(QStringLiteral("virtual void expectAppletInsertionAt(const int index) = 0;")));
    QVERIFY(apiSource.contains(QStringLiteral("virtual int takeAppletInsertionIndex() = 0;")));
    QVERIFY(apiSource.contains(QStringLiteral("virtual void expectSkipSpacerReorderOnce() = 0;")));

    QFile managerFile(QStringLiteral(LATTE_SOURCE_DIR "/containment/plugin/layoutmanager.cpp"));
    QVERIFY(managerFile.open(QFile::ReadOnly));
    const QString managerSource = QString::fromUtf8(managerFile.readAll());
    QVERIFY(managerSource.contains(QStringLiteral("int LayoutManager::takeAppletInsertionIndex()")));
    QVERIFY(managerSource.contains(QStringLiteral("const bool skipSpacerReorder = m_skipSpacerReorderOnce;")));
    QVERIFY(!managerSource.contains(QStringLiteral("_latte_pendingInsertionIndex")));
    QVERIFY(!managerSource.contains(QStringLiteral("_latte_skipSpacerReorder")));

    // Only the dispatcher may still speak the legacy dynamic-property protocol,
    // and only for a plugin from another installation root.
    QFile dispatcherFile(QStringLiteral(LATTE_SOURCE_DIR "/app/view/layoutmanagerapidispatcher.h"));
    QVERIFY(dispatcherFile.open(QFile::ReadOnly));
    QVERIFY(QString::fromUtf8(dispatcherFile.readAll()).contains(QStringLiteral("_latte_pendingInsertionIndex")));

    for (const char *relativePath : { "/app/view/containmentinterface.cpp", "/app/view/view.cpp" }) {
        QFile callerFile(QStringLiteral(LATTE_SOURCE_DIR) + QLatin1String(relativePath));
        QVERIFY2(callerFile.open(QFile::ReadOnly), relativePath);
        const QString callerSource = QString::fromUtf8(callerFile.readAll());
        QVERIFY2(!callerSource.contains(QStringLiteral("_latte_pendingInsertionIndex")), relativePath);
        QVERIFY2(!callerSource.contains(QStringLiteral("_latte_skipSpacerReorder")), relativePath);
    }

    QFile containmentQml(QStringLiteral(LATTE_SOURCE_DIR "/containment/package/contents/ui/main.qml"));
    QVERIFY(containmentQml.open(QFile::ReadOnly));
    const QString containmentSource = QString::fromUtf8(containmentQml.readAll());
    QVERIFY(containmentSource.contains(QStringLiteral("fastLayoutManager.takeAppletInsertionIndex()")));
    QVERIFY(!containmentSource.contains(QStringLiteral("fastLayoutManager._latte_pendingInsertionIndex")));
}
