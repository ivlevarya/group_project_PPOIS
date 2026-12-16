import logging
from pathlib import Path
from typing import Annotated, Literal
from urllib.parse import quote

from argon2 import PasswordHasher
from fastapi import FastAPI, HTTPException, Depends, File, Form, Path as PathParam, Query, Request, Response, UploadFile
from fastapi.responses import FileResponse, HTMLResponse, RedirectResponse
from fastapi.security import HTTPBearer, HTTPAuthorizationCredentials
from pydantic import BaseModel, EmailStr, Field, FiniteFloat, StringConstraints, model_validator
import os
import jwt

from datetime import date, datetime, timedelta, timezone
from dotenv import load_dotenv


from api import medspase_core

app = FastAPI(title="MedSpase", version="0.1.0")
logger = logging.getLogger(__name__)
START_PAGE = Path(__file__).resolve().parents[1] / "frotended" / "start.html"
DASHBOARD_PAGE = START_PAGE.with_name("main page.html")
ANALYSES_PAGE = START_PAGE.with_name("analyses.html")
MEDICATIONS_PAGE = START_PAGE.with_name("pills.html")
DOCTORS_PAGE = START_PAGE.with_name("doctors.html")
SETTINGS_PAGE = START_PAGE.with_name("settings.html")


@app.get("/", include_in_schema=False)
def start_page():
    return FileResponse(START_PAGE, headers={"Cache-Control": "no-store"})


@app.get("/health", tags=["System"])
def health_check():
    return {
        "status": "ok",
        "service": "MedSpase API"
    }

bearer_scheme = HTTPBearer(auto_error=False)
SESSION_COOKIE = "medspace_session"
SESSION_DURATION = timedelta(minutes=45)

DB_PATH = str(
    Path(__file__).resolve().parents[1]
    / "project"
    / "database"
    / "medspace.db"
)


password_hasher = PasswordHasher()

load_dotenv(Path(__file__).resolve().parents[1] / ".env")

DB_PATH = os.getenv("MEDSPASE_DB_PATH", DB_PATH)
JWT_SECRET = os.getenv("MEDSPASE_JWT_SECRET")

if not JWT_SECRET or len(JWT_SECRET) < 32:
    raise RuntimeError("JWT secret is not configured")


OptionalMiddleName = Annotated[str, StringConstraints(strip_whitespace=True, max_length=40)] | None
ProfileName = Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]


class RegisterRequest(BaseModel):
    first_name: str
    last_name: str
    middle_name: OptionalMiddleName = None
    email: EmailStr
    password: str = Field(min_length=8)
    confirm_password: str
    accept_terms: Literal[True]

class LoginRequest(BaseModel):
    email: EmailStr
    password: str


@app.post("/auth/register", status_code=201)
def register(request: RegisterRequest):

    if request.password != request.confirm_password:
        raise HTTPException(status_code=400, detail="Passwords do not match")

    first_name = request.first_name.strip()
    last_name = request.last_name.strip()
    middle_name = request.middle_name or None
    email = str(request.email).lower()

    if not first_name or not last_name:
        raise HTTPException(status_code=400, detail="First name and last name are required")

    existing_user = medspase_core.get_user_by_email(DB_PATH, email)

    if existing_user is not None:
        raise HTTPException(status_code=409, detail="Email already registered")

    password_hash = password_hasher.hash(request.password)

    try:
        user_id = medspase_core.create_user(DB_PATH, first_name, last_name, email, password_hash, middle_name)
    except Exception as exc:
        if "UNIQUE constraint failed" in str(exc):
            raise HTTPException(
                status_code=409,
                detail="Email already registered"
            ) from exc
        raise HTTPException(
            status_code=500,
            detail="Registration failed"
        ) from exc

    return {
        "id": user_id,
        "first_name": first_name,
        "last_name": last_name,
        "middle_name": middle_name,
        "email": email
    }



from argon2.exceptions import VerifyMismatchError


def authenticate_user(email: str, password: str):
    user = medspase_core.get_user_by_email(DB_PATH, email)

    if user is None:
        return None

    try:
        password_hasher.verify(user["password_hash"],password)
    except VerifyMismatchError:
        return None

    return user


def require_login(request: LoginRequest):
    user = authenticate_user(str(request.email).lower(), request.password)
    if user is None:
        raise HTTPException(status_code=401, detail="Invalid email or password")
    return user


def create_access_token(user_id: int) -> str:
    return jwt.encode(
        {"sub": str(user_id), "exp": datetime.now(timezone.utc) + SESSION_DURATION},
        JWT_SECRET,
        algorithm="HS256",
    )


@app.post("/auth/login")
def login(request: LoginRequest):
    user = require_login(request)
    return {"access_token": create_access_token(user["id"]), "token_type": "bearer"}


def require_same_origin(request: Request):
    origin = f"{request.url.scheme}://{request.url.netloc}"
    if request.headers.get("origin") != origin:
        raise HTTPException(status_code=403, detail="Invalid request origin")


@app.post("/auth/session", status_code=204, response_class=Response, tags=["Auth"])
def sign_in_browser(credentials: LoginRequest, request: Request):
    require_same_origin(request)
    user = require_login(credentials)
    response = Response(status_code=204)
    response.set_cookie(
        SESSION_COOKIE,
        create_access_token(user["id"]),
        max_age=int(SESSION_DURATION.total_seconds()),
        httponly=True,
        secure=request.url.scheme == "https",
        samesite="lax",
    )
    return response


@app.post("/auth/logout", status_code=204, response_class=Response, tags=["Auth"])
def sign_out_browser(request: Request):
    require_same_origin(request)
    response = Response(status_code=204)
    response.delete_cookie(SESSION_COOKIE, httponly=True, secure=request.url.scheme == "https", samesite="lax")
    return response


def get_authenticated_user_id(
    request: Request,
    credentials: HTTPAuthorizationCredentials | None = Depends(bearer_scheme),
) -> int:
    token = None
    if credentials is not None:
        token = credentials.credentials
    elif "authorization" not in request.headers:
        token = request.cookies.get(SESSION_COOKIE)
        if token and request.method not in ("GET", "HEAD", "OPTIONS"):
            require_same_origin(request)

    if not token:
        raise HTTPException(
            status_code=401,
            detail="Authentication required",
            headers={"WWW-Authenticate": "Bearer"},
        )

    try:
        payload = jwt.decode(
            token, JWT_SECRET, algorithms=["HS256"], options={"require": ["sub", "exp"]}
        )
        user_id = int(payload["sub"])
        if user_id <= 0:
            raise ValueError("Invalid user ID")
    except (jwt.InvalidTokenError, ValueError, TypeError) as exc:
        raise HTTPException(
            status_code=401,
            detail="Invalid or expired token",
            headers={"WWW-Authenticate": "Bearer"},
        ) from exc

    return user_id


def authenticated_page(request: Request, page: Path, *, include_session: bool = False):
    headers = {"Cache-Control": "no-store"}
    try:
        user_id = get_authenticated_user_id(request, credentials=None)
    except HTTPException as exc:
        if exc.status_code != 401:
            raise
        return RedirectResponse("/#login", status_code=303, headers=headers)
    if not include_session:
        return FileResponse(page, headers=headers)

    try:
        # Keep profile data inside the JSON script even if a name contains HTML.
        session_json = browser_session(user_id).model_dump_json().replace("<", r"\u003c")
    except RuntimeError:
        logger.exception("Could not load browser profiles")
        session_json = "null"

    html = page.read_text(encoding="utf-8")
    return HTMLResponse(html.replace("__MEDSPACE_BROWSER_SESSION__", session_json, 1), headers=headers)


@app.get("/app", include_in_schema=False)
def dashboard(request: Request):
    return authenticated_page(request, DASHBOARD_PAGE)


@app.get("/app/analyses", include_in_schema=False)
def analyses_page(request: Request):
    return authenticated_page(request, ANALYSES_PAGE, include_session=True)


@app.get("/app/medications", include_in_schema=False)
def medications_page(request: Request):
    return authenticated_page(request, MEDICATIONS_PAGE, include_session=True)


@app.get("/app/doctors", include_in_schema=False)
def doctors_page(request: Request):
    return authenticated_page(request, DOCTORS_PAGE, include_session=True)


@app.get("/app/settings", include_in_schema=False)
def settings_page(request: Request):
    return authenticated_page(request, SETTINGS_PAGE, include_session=True)


@app.get("/assets/visits.js", include_in_schema=False)
def visits_script():
    return FileResponse(DOCTORS_PAGE.with_name("visits.js"), media_type="text/javascript",
                        headers={"Cache-Control": "no-cache"})


@app.get("/assets/measurement-display.js", include_in_schema=False)
def measurement_display_script():
    return FileResponse(START_PAGE.with_name("measurement-display.js"), media_type="text/javascript",
                        headers={"Cache-Control": "no-cache"})


@app.get("/auth/me")
def get_me(user_id: int = Depends(get_authenticated_user_id)):
    return {
        "id": user_id
    }


PatientId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
MeasurementTypeId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
AuthenticatedUserId = Annotated[int, Depends(get_authenticated_user_id)]


class ConfirmAccountRequest(BaseModel):
    current_password: Annotated[str, StringConstraints(min_length=1)]


class ChangePasswordRequest(ConfirmAccountRequest):
    new_password: Annotated[str, StringConstraints(min_length=8)]
    confirm_password: str

    @model_validator(mode="after")
    def check_password_confirmation(self):
        if self.new_password != self.confirm_password:
            raise ValueError("Passwords do not match")
        return self


def verify_current_password(user_id: int, password: str) -> str:
    password_hash = medspase_core.get_password_hash_by_id(DB_PATH, user_id)
    if password_hash is None:
        raise HTTPException(status_code=401, detail="Account no longer exists")
    try:
        password_hasher.verify(password_hash, password)
    except VerifyMismatchError as exc:
        raise HTTPException(status_code=403, detail="Incorrect current password") from exc
    return password_hash


@app.put("/auth/password", status_code=204, response_class=Response, tags=["Auth"])
def change_password(request: ChangePasswordRequest, user_id: AuthenticatedUserId):
    expected_hash = verify_current_password(user_id, request.current_password)
    password_hash = password_hasher.hash(request.new_password)
    if not medspase_core.update_password_hash(DB_PATH, user_id, expected_hash, password_hash):
        raise HTTPException(status_code=409, detail="Account changed. Try again.")


@app.delete("/auth/account", status_code=204, response_class=Response, tags=["Auth"])
def delete_account(data: ConfirmAccountRequest, user_id: AuthenticatedUserId, request: Request):
    expected_hash = verify_current_password(user_id, data.current_password)
    if not medspase_core.delete_account(DB_PATH, user_id, expected_hash):
        raise HTTPException(status_code=409, detail="Account changed. Try again.")
    response = Response(status_code=204)
    response.delete_cookie(SESSION_COOKIE, httponly=True, secure=request.url.scheme == "https", samesite="lax")
    return response



class PatientSummary(BaseModel):
    id: int
    name: str
    is_self: bool


class MeasurementTypeRequest(BaseModel):
    name: Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]
    unit: Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]


class MeasurementTypeResponse(MeasurementTypeRequest):
    id: int
    builtin_code: str | None
    requires_secondary: bool


class MeasurementValueRequest(BaseModel):
    value: FiniteFloat
    secondary_value: FiniteFloat | None = None


class MeasurementResponse(MeasurementValueRequest):
    date: date


class CalendarMeasurementSeries(BaseModel):
    type: MeasurementTypeResponse
    readings: list[MeasurementResponse]


def call_patient_core(action, *args):
    try:
        return action(DB_PATH, *args)
    except medspase_core.PatientResourceNotFound as exc:
        raise HTTPException(status_code=404, detail=str(exc)) from exc
    except medspase_core.AnalysisAlreadyCompleted as exc:
        raise HTTPException(status_code=409, detail=str(exc)) from exc
    except ValueError as exc:
        raise HTTPException(status_code=422, detail=str(exc)) from exc


@app.get("/patients", response_model=list[PatientSummary])
def list_patients(user_id: AuthenticatedUserId):
    return medspase_core.list_patients(DB_PATH, user_id)


class BrowserPatient(PatientSummary):
    first_name: str | None = None
    last_name: str | None = None
    middle_name: str | None = None
    age: int | None = None
    height_cm: float | None = None
    weight_kg: float | None = None


class BrowserSession(BaseModel):
    user_id: str
    patients: list[BrowserPatient]


def browser_session(user_id: int) -> BrowserSession:
    return BrowserSession(user_id=str(user_id), patients=list_patients(user_id))


@app.get("/auth/session", response_model=BrowserSession, tags=["Auth"])
def read_browser_session(user_id: AuthenticatedUserId, response: Response):
    response.headers["Cache-Control"] = "no-store"
    return browser_session(user_id)


class PatientProfileRequest(BaseModel):
    first_name: ProfileName
    last_name: ProfileName
    middle_name: OptionalMiddleName = None
    age: Annotated[int, Field(ge=0, le=120, strict=True)] | None = None
    height_cm: Annotated[FiniteFloat, Field(gt=0)] | None = None
    weight_kg: Annotated[FiniteFloat, Field(gt=0)] | None = None


@app.post("/patients", response_model=BrowserPatient, status_code=201)
def create_family_profile(request: PatientProfileRequest, user_id: AuthenticatedUserId):
    return call_patient_core(
        medspase_core.create_family_profile, user_id,
        request.first_name, request.last_name, request.middle_name or None,
        request.age, request.height_cm, request.weight_kg,
    )


@app.put("/patients/{patient_id}/profile", status_code=204, response_class=Response)
def update_patient_profile(patient_id: PatientId, request: PatientProfileRequest, user_id: AuthenticatedUserId):
    call_patient_core(
        medspase_core.update_patient_profile, user_id, patient_id,
        request.first_name, request.last_name, request.middle_name or None,
        request.age, request.height_cm, request.weight_kg,
    )


@app.delete("/patients/{patient_id}", status_code=204, response_class=Response)
def delete_family_profile(patient_id: PatientId, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.delete_family_profile, user_id, patient_id)


@app.get("/patients/{patient_id}/measurement-types", response_model=list[MeasurementTypeResponse])
def list_measurement_types(patient_id: PatientId, user_id: AuthenticatedUserId):
    return call_patient_core(medspase_core.list_measurement_types, user_id, patient_id)


@app.post("/patients/{patient_id}/measurement-types", response_model=MeasurementTypeResponse,
          status_code=201)
def create_measurement_type(
    patient_id: PatientId, request: MeasurementTypeRequest, user_id: AuthenticatedUserId
):
    return call_patient_core(
        medspase_core.create_measurement_type, user_id, patient_id, request.name, request.unit
    )


@app.delete("/patients/{patient_id}/measurement-types/{measurement_type_id}",
            status_code=204, response_class=Response)
def delete_custom_measurement_type(
    patient_id: PatientId, measurement_type_id: MeasurementTypeId, user_id: AuthenticatedUserId
):
    call_patient_core(medspase_core.delete_custom_measurement_type, user_id, patient_id, measurement_type_id)


@app.put("/patients/{patient_id}/measurements/{measurement_type_id}/{measurement_date}",
         response_model=MeasurementResponse)
def save_measurement(
    patient_id: PatientId, measurement_type_id: MeasurementTypeId, measurement_date: date,
    request: MeasurementValueRequest, user_id: AuthenticatedUserId
):
    call_patient_core(
        medspase_core.save_daily_measurement, user_id, patient_id, measurement_type_id,
        measurement_date.isoformat(), request.value, request.secondary_value
    )
    return MeasurementResponse(date=measurement_date, **request.model_dump())


@app.delete("/patients/{patient_id}/measurements/{measurement_type_id}/{measurement_date}",
            status_code=204, response_class=Response)
def delete_daily_measurement(
    patient_id: PatientId, measurement_type_id: MeasurementTypeId, measurement_date: date,
    user_id: AuthenticatedUserId
):
    call_patient_core(
        medspase_core.delete_daily_measurement, user_id, patient_id, measurement_type_id,
        measurement_date.isoformat()
    )


@app.get("/patients/{patient_id}/measurements/{measurement_type_id}",
         response_model=list[MeasurementResponse])
def get_measurement_history(
    patient_id: PatientId, measurement_type_id: MeasurementTypeId, from_date: date, to_date: date,
    user_id: AuthenticatedUserId
):
    return call_patient_core(
        medspase_core.get_measurement_history, user_id, patient_id, measurement_type_id,
        from_date.isoformat(), to_date.isoformat()
    )


@app.get("/patients/{patient_id}/measurement-calendar", response_model=list[CalendarMeasurementSeries])
def get_measurement_calendar(
    patient_id: PatientId, from_date: date, to_date: date, user_id: AuthenticatedUserId,
    response: Response,
):
    if not 0 <= (to_date - from_date).days <= 62:
        raise HTTPException(status_code=422, detail="Invalid calendar date range")

    types = list_measurement_types(patient_id, user_id)
    response.headers["Cache-Control"] = "no-store"
    return [
        {"type": kind, "readings": get_measurement_history(patient_id, kind["id"], from_date, to_date, user_id)}
        for kind in types
    ]


MedicationId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
MealRelation = Literal["fasting", "before_meal", "with_meal", "after_meal", "independent"]


class MedicationRequest(BaseModel):
    name: Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]
    intake_times: list[str] = Field(examples=[["10:00", "20:00"]])
    start_date: date | None = Field(default=None, description="Required for a course")
    end_date: date | None = Field(default=None, description="Leave empty for ongoing daily intake")
    meal_relation: MealRelation
    notes: str = ""

    @model_validator(mode="after")
    def require_course_start(self):
        if self.end_date is not None and self.start_date is None:
            raise ValueError("Start date is required for a course")
        return self


class MedicationResponse(MedicationRequest):
    id: int
    start_date: date


@app.get("/patients/{patient_id}/medications", response_model=list[MedicationResponse])
def list_medications(patient_id: PatientId, user_id: AuthenticatedUserId, on_date: date | None = None):
    """List all cards, or only those with intake times on the given date."""
    return call_patient_core(
        medspase_core.list_medications, user_id, patient_id, on_date.isoformat() if on_date else None
    )


def medication_core_fields(request: MedicationRequest, start_date: date | None):
    return (
        request.name,
        start_date.isoformat() if start_date else None,
        request.end_date.isoformat() if request.end_date else None,
        request.intake_times,
        getattr(medspase_core.MealRelation, request.meal_relation),
        request.notes,
    )


@app.post("/patients/{patient_id}/medications", response_model=MedicationResponse, status_code=201)
def create_medication(patient_id: PatientId, request: MedicationRequest, user_id: AuthenticatedUserId):
    return call_patient_core(
        medspase_core.create_medication, user_id, patient_id,
        *medication_core_fields(request, request.start_date or date.today())
    )


@app.get("/patients/{patient_id}/medications/{medication_id}", response_model=MedicationResponse)
def get_medication(patient_id: PatientId, medication_id: MedicationId, user_id: AuthenticatedUserId):
    return call_patient_core(medspase_core.get_medication, user_id, patient_id, medication_id)


@app.put("/patients/{patient_id}/medications/{medication_id}", response_model=MedicationResponse)
def update_medication(
    patient_id: PatientId, medication_id: MedicationId, request: MedicationRequest,
    user_id: AuthenticatedUserId
):
    return call_patient_core(
        medspase_core.update_medication, user_id, patient_id, medication_id,
        *medication_core_fields(request, request.start_date)
    )


@app.delete("/patients/{patient_id}/medications/{medication_id}", status_code=204, response_class=Response)
def delete_medication(patient_id: PatientId, medication_id: MedicationId, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.delete_medication, user_id, patient_id, medication_id)
    return Response(status_code=204)


AnalysisId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
AnalysisStatus = Literal["planned", "completed"]
AnalysisName = Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]
MAX_ANALYSIS_PDF_SIZE = 10 * 1024 * 1024


class PlanAnalysisRequest(BaseModel):
    name: AnalysisName
    due_date: date
    note: str = ""


class UpdateAnalysisRequest(BaseModel):
    name: AnalysisName
    due_date: date | None = None
    note: str = ""
    result: str | None = None


class CompleteAnalysisRequest(BaseModel):
    completed_date: date | None = None
    result: str | None = None


class AnalysisResponse(BaseModel):
    id: int
    name: str
    status: AnalysisStatus
    due_date: date | None
    completed_date: date | None
    result: str | None
    attachment_file_name: str | None
    note: str


@app.get("/patients/{patient_id}/analyses", response_model=list[AnalysisResponse], tags=["Analyses"])
def list_analyses(
    patient_id: PatientId, user_id: AuthenticatedUserId, response: Response,
    status: AnalysisStatus | None = None,
):
    response.headers["Cache-Control"] = "no-store"
    filter_status = getattr(medspase_core.AnalysisStatus, status) if status else None
    return call_patient_core(medspase_core.list_analyses, user_id, patient_id, filter_status)


@app.post("/patients/{patient_id}/analyses", response_model=AnalysisResponse, status_code=201, tags=["Analyses"])
def plan_analysis(patient_id: PatientId, request: PlanAnalysisRequest, user_id: AuthenticatedUserId):
    return call_patient_core(
        medspase_core.plan_analysis, user_id, patient_id, request.name, request.due_date.isoformat(), request.note
    )


@app.put("/patients/{patient_id}/analyses/{analysis_id}", response_model=AnalysisResponse, tags=["Analyses"])
def update_analysis(patient_id: PatientId, analysis_id: AnalysisId, request: UpdateAnalysisRequest,
                    user_id: AuthenticatedUserId):
    return call_patient_core(
        medspase_core.update_analysis, user_id, patient_id, analysis_id, request.name,
        request.due_date.isoformat() if request.due_date else None, request.note, request.result,
    )


@app.delete("/patients/{patient_id}/analyses/{analysis_id}", status_code=204, response_class=Response, tags=["Analyses"])
def delete_analysis(patient_id: PatientId, analysis_id: AnalysisId, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.delete_analysis, user_id, patient_id, analysis_id)


@app.post("/patients/{patient_id}/analyses/{analysis_id}/complete",
          response_model=AnalysisResponse, tags=["Analyses"])
def complete_analysis(
    patient_id: PatientId, analysis_id: AnalysisId, user_id: AuthenticatedUserId,
    request: CompleteAnalysisRequest | None = None,
):
    completed_date = request.completed_date if request else None
    return call_patient_core(
        medspase_core.complete_analysis, user_id, patient_id, analysis_id,
        (completed_date or date.today()).isoformat(), request.result if request else None,
    )


def read_analysis_pdf(file: UploadFile) -> tuple[str, bytes]:
    file_name = file.filename
    if not file_name:
        raise HTTPException(status_code=422, detail="Analysis file name is required")

    content = file.file.read(MAX_ANALYSIS_PDF_SIZE + 1)
    if len(content) > MAX_ANALYSIS_PDF_SIZE:
        raise HTTPException(status_code=413, detail="Analysis PDF exceeds 10 MiB")
    return file_name, content


@app.post("/patients/{patient_id}/analyses/{analysis_id}/attachment",
          response_model=AnalysisResponse, tags=["Analyses"])
def upload_analysis_pdf(
    patient_id: PatientId, analysis_id: AnalysisId, user_id: AuthenticatedUserId,
    file: Annotated[UploadFile, File(description="Result PDF, up to 10 MiB")],
    completed_date: Annotated[date | None, Form()] = None,
    result: Annotated[str | None, Form()] = None,
):
    file_name, content = read_analysis_pdf(file)
    return call_patient_core(
        medspase_core.attach_analysis_pdf, user_id, patient_id, analysis_id,
        (completed_date or date.today()).isoformat(), file_name, content, result,
    )


@app.put("/patients/{patient_id}/analyses/{analysis_id}/attachment",
         response_model=AnalysisResponse, tags=["Analyses"])
def replace_analysis_pdf(
    patient_id: PatientId, analysis_id: AnalysisId, user_id: AuthenticatedUserId,
    file: Annotated[UploadFile, File(description="Result PDF, up to 10 MiB")],
    result: Annotated[str | None, Form()] = None,
    clear_result: Annotated[bool, Form()] = False,
):
    file_name, content = read_analysis_pdf(file)
    return call_patient_core(
        medspase_core.replace_analysis_pdf, user_id, patient_id, analysis_id,
        file_name, content, "" if clear_result else result,
    )


@app.get("/patients/{patient_id}/analyses/{analysis_id}/attachment",
         response_class=Response, tags=["Analyses"],
         responses={200: {"content": {"application/pdf": {"schema": {"type": "string", "format": "binary"}}}}})
def open_analysis_pdf(
    patient_id: PatientId, analysis_id: AnalysisId, user_id: AuthenticatedUserId,
    download: bool = True,
):
    """Download the original PDF. Use download=false to display it inline."""
    file_name, content = call_patient_core(
        medspase_core.get_analysis_attachment, user_id, patient_id, analysis_id
    )
    disposition = "attachment" if download else "inline"
    return Response(
        content=content,
        media_type="application/pdf",
        headers={
            "Content-Disposition": f"{disposition}; filename*=UTF-8''{quote(file_name, safe='')}",
            "Cache-Control": "no-store",
            "X-Content-Type-Options": "nosniff",
        },
    )


DoctorId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
VisitId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
RequiredVisitText = Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]
VisitDate = date


class DoctorRequest(BaseModel):
    full_name: RequiredVisitText
    specialty: str = ""
    workplace: str = ""
    contacts: str = ""
    is_favorite: bool = False

    def to_core(self):
        return medspase_core.DoctorCard(
            self.full_name, self.specialty, self.workplace, self.contacts, self.is_favorite
        )


class DoctorResponse(DoctorRequest):
    id: int


class VisitRequest(BaseModel):
    title: RequiredVisitText
    doctor_name: str = ""
    date: VisitDate | None = None
    note: str = ""

    def to_core(self):
        return medspase_core.VisitDetails(
            self.title, self.doctor_name, self.date.isoformat() if self.date else None, self.note
        )


class VisitResponse(VisitRequest):
    id: int
    status: Literal["planned", "completed"]


class CreatedRecord(BaseModel):
    id: int


@app.get("/patients/{patient_id}/doctors", response_model=list[DoctorResponse], tags=["Doctors"])
def list_doctors(patient_id: PatientId, user_id: AuthenticatedUserId, response: Response,
                 favorites_only: bool = False):
    response.headers["Cache-Control"] = "no-store"
    return call_patient_core(medspase_core.list_doctors, user_id, patient_id, favorites_only)


@app.post("/patients/{patient_id}/doctors", response_model=CreatedRecord, status_code=201, tags=["Doctors"])
def add_doctor(patient_id: PatientId, request: DoctorRequest, user_id: AuthenticatedUserId):
    return {"id": call_patient_core(medspase_core.add_doctor, user_id, patient_id, request.to_core())}


@app.put("/patients/{patient_id}/doctors/{doctor_id}", status_code=204, response_class=Response, tags=["Doctors"])
def update_doctor(patient_id: PatientId, doctor_id: DoctorId, request: DoctorRequest, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.update_doctor, user_id, patient_id, doctor_id, request.to_core())


@app.delete("/patients/{patient_id}/doctors/{doctor_id}", status_code=204, response_class=Response, tags=["Doctors"])
def delete_doctor(patient_id: PatientId, doctor_id: DoctorId, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.delete_doctor, user_id, patient_id, doctor_id)


@app.get("/patients/{patient_id}/visits", response_model=list[VisitResponse], tags=["Visits"])
def list_visits(patient_id: PatientId, user_id: AuthenticatedUserId, response: Response,
                on_date: Annotated[date | None, Query(description="Current calendar date in the user's time zone")] = None):
    response.headers["Cache-Control"] = "no-store"
    return call_patient_core(
        medspase_core.list_visits, user_id, patient_id, (on_date or date.today()).isoformat()
    )


@app.post("/patients/{patient_id}/visits", response_model=CreatedRecord, status_code=201, tags=["Visits"])
def plan_visit(patient_id: PatientId, request: VisitRequest, user_id: AuthenticatedUserId):
    return {"id": call_patient_core(medspase_core.plan_visit, user_id, patient_id, request.to_core())}


@app.put("/patients/{patient_id}/visits/{visit_id}", status_code=204, response_class=Response, tags=["Visits"])
def update_visit(patient_id: PatientId, visit_id: VisitId, request: VisitRequest, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.update_visit, user_id, patient_id, visit_id, request.to_core())


@app.delete("/patients/{patient_id}/visits/{visit_id}", status_code=204, response_class=Response, tags=["Visits"])
def delete_visit(patient_id: PatientId, visit_id: VisitId, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.delete_visit, user_id, patient_id, visit_id)
