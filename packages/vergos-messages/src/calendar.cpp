// glib first: its headers have members named "signals", which Qt turns into
// a keyword once a Qt header is in.
#include <libecal/libecal.h>

#include "calendar.h"

#include <QDebug>
#include <QPointer>
#include <QThreadPool>
#include <QTimeZone>

void Calendar::add(const QString &message, const QString &title, const QString &notes, const QDateTime &start)
{
    // The calendar service may have to start first.
    QThreadPool::globalInstance()->start([self = QPointer<Calendar>(this), message, title, notes, start] {
        GError *error = nullptr;
        bool ok = false;
        ESourceRegistry *registry = e_source_registry_new_sync(nullptr, &error);
        ESource *source = registry ? e_source_registry_ref_default_calendar(registry) : nullptr;
        // Not waiting for an online calendar to be reached: it keeps the
        // event and passes it on.
        EClient *client = source ? e_cal_client_connect_sync(source, E_CAL_CLIENT_SOURCE_TYPE_EVENTS, guint32(-1), nullptr, &error) : nullptr;
        if (client) {
            ICalTimezone *zone = i_cal_timezone_get_builtin_timezone(QTimeZone::systemTimeZoneId().constData());
            if (!zone) {
                zone = i_cal_timezone_get_utc_timezone();
            }
            ICalComponent *event = i_cal_component_new_vevent();
            const auto stamp = [zone](const QDateTime &when) {
                ICalTime *time = i_cal_time_new_from_timet_with_zone(when.toSecsSinceEpoch(), FALSE, zone);
                i_cal_time_set_timezone(time, zone);
                return time;
            };
            gchar *uid = e_util_generate_uid();
            i_cal_component_set_uid(event, uid);
            g_free(uid);
            i_cal_component_set_summary(event, title.toUtf8().constData());
            i_cal_component_set_description(event, notes.toUtf8().constData());
            ICalTime *from = stamp(start);
            ICalTime *to = stamp(start.addSecs(3600));
            // As properties with their zone: set_dtstart alone would write a
            // time that floats.
            const auto put = [event, zone](ICalProperty *property) {
                if (zone != i_cal_timezone_get_utc_timezone()) {
                    i_cal_property_take_parameter(property, i_cal_parameter_new_tzid(i_cal_timezone_get_tzid(zone)));
                }
                i_cal_component_take_property(event, property);
            };
            put(i_cal_property_new_dtstart(from));
            put(i_cal_property_new_dtend(to));
            g_object_unref(from);
            g_object_unref(to);
            e_cal_client_add_timezone_sync(E_CAL_CLIENT(client), zone, nullptr, nullptr);
            ok = e_cal_client_create_object_sync(E_CAL_CLIENT(client), event, E_CAL_OPERATION_FLAG_NONE, nullptr, nullptr, &error);
            g_object_unref(event);
            g_object_unref(client);
        }
        if (error) {
            qWarning("messages: the event was not added: %s", error->message);
            g_clear_error(&error);
        }
        g_clear_object(&source);
        g_clear_object(&registry);
        if (self) {
            QMetaObject::invokeMethod(self, [self, message, start, ok] {
                if (self) {
                    Q_EMIT self->added(message, start, ok);
                }
            }, Qt::QueuedConnection);
        }
    });
}
