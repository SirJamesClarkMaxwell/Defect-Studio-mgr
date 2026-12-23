#pragma once

#include <functional>
#include <optional>
#include <filesystem>

#include "App/ApplicationLifecycle.hpp"
#include "App/ApplicationState.hpp"
#include "App/CreationSession.hpp"
#include "App/Managers/ConfigManager.hpp"
#include "App/RemoteControl.hpp"
#include "App/RendererRuntimeOpenCoordinator.hpp"
#include "App/StructureLifecycleCoordinator.hpp"
#include "App/Window.hpp"
#include "Core/Capabilities/CapabilityService.hpp"
#include "Core/Assets/AssetManager.hpp"
#include "Core/Diagnostics/StructuredError.hpp"
#include "Core/EventSystem/DispatchingEventSystem/PlatformEvents/PlatformEvent.hpp"
#include "Core/EventSystem/BusEventSystem/EventBus.hpp"
#include "Core/EventSystem/DispatchingEventSystem/EventQueue.hpp"
#include "Core/JobSystem/JobSystem.hpp"
#include "Core/LayerStack.hpp"
#include "Core/Notifications/Notifier.hpp"
#include "Core/Logging/Logger.hpp"
#include "Core/ProgressTrackingSystem/ProgressTracker.hpp"
#include "Core/Utils/Path.hpp"
#include "Domain/Crystal/ElementProperties.hpp"
#include "Renderer/AtomStyleTable.hpp"

struct ImVec4;
struct ImGuiIO;

namespace DefectStudio
{
	class ApplicationEventController;
	class CoreLayer;
	class LogRegistry;

	class Application
	{
	public:
		// Create a fully initialized application instance (may fail internally; check Run()).
		static Application Create(int argc, char **argv);
		// Run the main loop until shutdown is requested; returns exit code.
		int Run();
		// Request shutdown; safe to call multiple times.
		void Shutdown();
		~Application();

		// Queue a platform event for main-thread processing.
		static void EmitEvent(EventVariant event);
		// Present a blocking error dialog on the main thread.
		void ShowBlockingError(const StructuredError &error);

		// Global accessor for layers and demos
		// Precondition: Application was created.
		static Application &Get();

		// Runtime service accessors
		// Precondition: CoreLayer initialized.
		EventBus &GetEventBus();
		[[nodiscard]] Ref<EventBus> GetEventBusRef() const;
		[[nodiscard]] Notifier &GetNotifier();
		[[nodiscard]] Ref<Notifier> GetNotifierRef() const;
		[[nodiscard]] CapabilityService &GetCapabilityService();
		[[nodiscard]] AssetManager &GetAssetManager();
		[[nodiscard]] Ref<LogRegistry> GetLogRegistry() const;
		// Precondition: CoreLayer initialized.
		JobSystem &GetJobSystem();
		// Precondition: CoreLayer initialized.
		ProgressTracker &GetProgressTracker();
		[[nodiscard]] WeakRef<ConfigManager> GetConfigManager() const;
		[[nodiscard]] const ApplicationConfig &GetConfig() const;

		// Event processing entry point for concrete event types.
		template <typename TEvent>
		void OnEvent(TEvent &event);

	private:
		Application(int argc, char **argv);
		Application(const Application &) = delete;
		Application &operator=(const Application &) = delete;
		Application(Application &&) = delete;
		Application &operator=(Application &&) = delete;
		
		// High-level lifecycle orchestration
		bool createFromSpecification(const ApplicationSpecification &specification);
		bool beginCreateFromSpecification();
		bool bootstrapApplicationConfiguration();
		bool initializeEventInfrastructure();
		bool initializeWindowingAndGraphics();
		bool initializeApplicationLayers();
		bool initializeCoreRuntimeServices();
		bool finishCreateFromSpecification();
		void shutdownInternal();
		
		// High-level runtime flow
		void onUpdate(float deltaTime);
		void onRender(const ImVec4 &clearColor, float frameRate);
		template <typename TEvent>
		void dispatchEventToLayers(TEvent &event);
		void mainLoop();
		void runMainLoopFrame(const ImVec4 &clearColor, ImGuiIO &io);
		void startRemoteControl(const RemoteControl::Options &options);
		void initializeLogger() const;
		void shutdownLogger() const;
		void logStartupSpecification() const;

		// Runtime services lifecycle
		bool initializeEventDispatchingSystem();
		bool initializeCoreLayerSystems();
		bool initializeAssetManager();

		// Configuration API
		bool bootstrapConfiguration();
		void applySpecificationFromDefaultConfig();
		bool persistUiSettings();

		// Low-level platform/graphics setup
		void setupDefaultLayers();
		bool initializeGlfw();
		bool createMainWindow();
		bool initializeGraphics();
		
		void shutdownWindow();
		void shutdownGlfw();
		void configureInputBackend();

		// Low-level frame and UI helpers
		void beginFrame();
		void renderFrame(const ImVec4 &clearColor, float frameRate);
		// Clears + swaps once, before ImGuiLayer exists. Called right after window creation so the
		// OS stops marking the window "Not Responding" during the blocking Python/layer bootstrap
		// that follows (setupDefaultLayers) - see docs/work/project/TODO.md startup hotfix.
		void presentLoadingFrame();

		// Event queue internals
		// Extension point: external event pump for test harness or offline tools.
		// Not currently called from production code. Do not remove.
		// static void ProcessQueuedEvents();
		void queueEvent(EventVariant event);
		void processPendingEvents();

	private:
		EventQueue m_EventQueue;
		Ref<EventBus> m_EventBus;
		Unique<ApplicationEventController> m_EventController;
		LayerStack m_LayerStack;
		Ref<LogRegistry> m_LogRegistry;
		
		Ref<CapabilityService> m_CapabilityService;
		Ref<Notifier> m_Notifier;
		
		ApplicationConfig m_Config;
		Ref<AssetManager> m_AssetManager;
		Ref<ConfigManager> m_ConfigManager;

		ApplicationRuntimeState m_Runtime;
		ApplicationGraphicsState m_Graphics;

		// Captured from ComposeRendererStartup's asset bundle for reuse by runtime structure opens
		// (Project Tree "Open Defect") - see RendererRuntimeOpenCoordinator.
		AtomStyleTable m_RendererAtomStyleTable;
		Path m_RendererAtomStylesPath;
		ElementPropertiesTable m_RendererElementPropertiesTable;
		Unique<RendererRuntimeOpenCoordinator> m_RendererRuntimeOpenCoordinator;

		// Structure creation lifecycle: the registry is the single source of truth for in-progress
		// creation sessions (shared with the UI), the coordinator owns the add-to-project workflow.
		Ref<CreationSessionRegistry> m_CreationSessionRegistry;
		Unique<StructureLifecycleCoordinator> m_StructureLifecycleCoordinator;


		// Singleton ownership
		static std::optional<std::reference_wrapper<Application>> s_Instance;
	};
} // namespace DefectStudio
