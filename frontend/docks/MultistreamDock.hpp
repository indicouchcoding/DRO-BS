#pragma once

/* DROBS multi-streaming: a dock that sends the main stream to more
 * platforms at once. Each extra destination is an RTMP output that reuses
 * the main stream's encoders, so it costs upload bandwidth only, no CPU or
 * GPU. The destinations start and stop with the main stream and are saved
 * per profile in drobs-multistream.json. The decisions (presets, checks,
 * duplicates, upload estimate) are rust/obs-multistream. */

#include <obs-frontend-api.h>
#include <obs.hpp>

#include <QDockWidget>
#include <QPointer>
#include <QString>

#include <cstdint>
#include <memory>
#include <vector>

class OBSBasic;
class QLabel;
class QPushButton;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

class MultistreamDock : public QDockWidget {
public:
	explicit MultistreamDock(OBSBasic *main);
	~MultistreamDock() override;

	/* Creates the dock and adds it to the Docks menu, hidden the first
	 * time. */
	static void Create(OBSBasic *main);

	struct Destination {
		uint64_t id = 0;
		QString name;
		int platform = 0;
		QString server;
		QString key;
		bool enabled = true;

		/* While it streams. */
		OBSOutputAutoRelease output;
		OBSServiceAutoRelease service;
		OBSSignal startSignal;
		OBSSignal stopSignal;
		OBSSignal reconnectSignal;
		OBSSignal reconnectSuccessSignal;
		QPointer<MultistreamDock> dock;

		enum class State { Off, Waiting, Connecting, Live, Reconnecting, Failed };
		State state = State::Off;
		QString detail;
		uint64_t lastBytes = 0;
		int kbps = 0;
	};

private:
	OBSBasic *main;
	std::vector<std::unique_ptr<Destination>> destinations;
	uint64_t nextId = 1;
	bool mainLive = false;

	QTreeWidget *list = nullptr;
	QPushButton *editButton = nullptr;
	QPushButton *removeButton = nullptr;
	QLabel *footer = nullptr;
	QTimer *statsTimer = nullptr;
	bool filling = false;

	static void FrontendEvent(enum obs_frontend_event event, void *param);
	static void OutputStarted(void *param, calldata_t *cd);
	static void OutputStopped(void *param, calldata_t *cd);
	static void OutputReconnecting(void *param, calldata_t *cd);
	static void OutputReconnected(void *param, calldata_t *cd);

	Destination *Find(uint64_t id);
	Destination *Selected();

	void Load();
	void Save();
	void Fill();
	void UpdateRow(Destination &d);
	void UpdateFooter();
	void UpdateStats();

	void AddDestination();
	void EditDestination(Destination *d);
	void RemoveDestination();
	bool ShowEditor(Destination &d, bool adding);
	QString CheckEditor(const QString &server, const QString &key, uint64_t id) const;
	void OnItemChanged(QTreeWidgetItem *item, int column);

	void StartAll();
	void StopAll(bool force);
	void Start(Destination &d);
	void Stop(Destination &d, bool force);
	void Release(Destination &d);

	void OnStarted(uint64_t id);
	void OnStopped(uint64_t id, int code, const QString &error);
	void OnReconnecting(uint64_t id, int seconds);
	void OnReconnected(uint64_t id);
};
